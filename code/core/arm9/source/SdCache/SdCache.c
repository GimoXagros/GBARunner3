#include "common.h"
#include <string.h>
#include "Fat/ff.h"
#include "Fat/diskio.h"
#include "Fat/FsIpc.h"
#include "VirtualMachine/VMNestedIrq.h"
#include "cp15.h"
#include "Cpsr.h"
#include "SdCache.h"
#include "Peripherals/DmaTransfer.h"
#include "JitPatcher/JitCommon.h"

typedef struct
{
    vu16 cacheBlock;
    vu32 romBlock;
    FsWaitToken* token;
} SdcFetch;

static SdcFetch sCurrentFetch;

[[gnu::section(".vramhi.bss")]]
void* sdc_romBlockToCacheBlock[SDC_ROM_BLOCK_COUNT];

/// @brief Random generator state for random cache replacement.
static u32 sRandomState;

/// @brief Maps sd cache blocks to rom blocks.
static u16 sCacheBlockToRomBlock[SDC_BLOCK_COUNT];

/// @brief The number of usable blocks in the cache. This can be less than the
///        total number of cache blocks when some blocks are permanently loaded.
static u32 sBlockCount;

static u32 sTabuLevel;
static u32 sTabuBlocks[2];
vu32 gSdCacheIrqForbiddenRomBlockReplacementRange;

static DWORD sClusterTable[512];

// temporarily
extern FIL gFile;

#ifdef GBAR3_BLOCKDS
static u32 sHand;
u16 sdc_recent[SDC_BLOCK_COUNT];

// Sequencer reads are interleaved with sample DMA. Give the currently
// playing score the same second chance as DMA pages, without loading it.
[[gnu::section(".ewram"), gnu::noinline]]
static void touchMusicPage(u32 address)
{
    const u32 index = (address - 0x08000000) >> SDC_BLOCK_SHIFT;
    if (index < SDC_ROM_BLOCK_COUNT)
        sdc_touch(sdc_romBlockToCacheBlock[index]);
}

[[gnu::section(".ewram"), gnu::noinline]]
static void touchMixerTracks(void)
{
    const vu32* player = (const vu32*)0x03007300;
    if (dma_mp2kHighRing != MP2K_PUBLISHED_RING ||
        *(vu32*)0x03007FF0 != 0x0203E300 || *(vu32*)0x0203E310 != 448 ||
        player[0x2C / 4] != 0x0203FAA0 || *(vu8*)0x03007308 != 16)
        return;

    touchMusicPage(player[0]);
    touchMusicPage(player[0x30 / 4]);
    for (u32 track = 0x0203FAA0; track < 0x0203FFA0; track += 0x50)
        if (*(vu8*)track & 0x80)
            touchMusicPage(*(vu32*)(track + 0x40));
}

// The first reads in the field loader cluster in one guest callback on
// return. Limit ongoing credits so the combat working set can still fit.
enum { FIELD_PAGES = 20 };
[[gnu::section(".ewram.bss")]] static struct
{
    u16 pages[FIELD_PAGES];
    unsigned count;
    bool loading;
    bool hasSnapshot;
    u16 resident[SDC_BLOCK_COUNT];
} sField;

[[gnu::section(".ewram"), gnu::noinline]]
static void rememberFieldPages(u32 romBlock)
{
    if (dma_mp2kHighRing != MP2K_PUBLISHED_RING || *(vu32*)0x03007FF0 != 0x0203E300)
        return;
    if (*(vu32*)0x030030F4 == 0x08056809)
    {
        if (!sField.loading)
        {
            if (sField.hasSnapshot && *(vu32*)0x0203E310 == 448)
            {
                // On return, favor surviving field data over the previous scene.
                memset(sdc_recent, 0, sizeof(sdc_recent));
                for (unsigned i = 0; i < SDC_BLOCK_COUNT; ++i)
                {
                    const u32 page = sField.resident[i];
                    if (page < SDC_ROM_BLOCK_COUNT)
                        sdc_touch(sdc_romBlockToCacheBlock[page]);
                }
            }
            sField.count = 0;
        }
        sField.loading = true;
        if (sField.count < FIELD_PAGES && romBlock < SDC_ROM_BLOCK_COUNT)
            sField.pages[sField.count++] = romBlock;
        return;
    }
    if (sField.loading)
    {
        // A nearly warm load can miss just one page. Keep the other resident IDs for the next visit.
        sField.hasSnapshot = sField.count < FIELD_PAGES;
        if (sField.hasSnapshot)
            memcpy(sField.resident, sCacheBlockToRomBlock, sizeof(sField.resident));
        sField.loading = false;
    }
    if (*(vu32*)0x0203E310 == 448)
        for (unsigned i = 0; i < sField.count; ++i)
            sdc_touch(sdc_romBlockToCacheBlock[sField.pages[i]]);
}

// Give recently executed code and DMA pages a second chance. Never recycle
// a suspended reader's block, a pinned patch or the interrupted IRQ range.
[[gnu::noinline]] static u32 selectClockBlock(u32 forbidden)
{
    for (u32 i = 0; i < 2 * sBlockCount; ++i)
    {
        if (sHand >= sBlockCount)
            sHand = 0;
        const u32 block = sHand++;
        const u32 old = sCacheBlockToRomBlock[block];
        if ((sTabuLevel > 0 && block == sTabuBlocks[0]) ||
            (sTabuLevel > 1 && block == sTabuBlocks[1]) ||
            ((forbidden & 0xFFFF) <= old && old < (forbidden >> 16)))
            continue;
        if (!sdc_recent[block])
            return block;
        sdc_recent[block] = 0;
    }
    return SDC_BLOCK_INVALID;
}
#endif

/// @brief Returns a cache block to replace.
/// @return The index of the cache block to replace.
static u32 getBlockToReplace(void)
{
    sRandomState = sRandomState * 1566083941u + 2531011u;
    u32 maxPlusOne = sBlockCount;
    if (sTabuBlocks[0] != SDC_BLOCK_INVALID)
    {
        maxPlusOne--;
    }
    if (sTabuLevel > 0 && sTabuBlocks[1] != SDC_BLOCK_INVALID)
    {
        maxPlusOne--;
    }
    u32 block = ((sRandomState >> 16) * maxPlusOne) >> 16;
    if (block == sTabuBlocks[0])
    {
        block = maxPlusOne;
    }
    else if (sTabuLevel > 0 && block == sTabuBlocks[1])
    {
        block = maxPlusOne + 1;
    }

    return block;
}

static bool isCurrentlyFetching(void)
{
    return sCurrentFetch.cacheBlock != SDC_BLOCK_INVALID;
}

static void publishCacheBlock(u32 romBlock, u32 cacheBlock)
{
    // Synthesized fills arrive here with IRQs enabled. Snapshot, retire and
    // publish as one ownership transaction, just like completed disk reads.
    const u32 irqs = arm_disableIrqs();
    void* previous = sdc_romBlockToCacheBlock[romBlock];
    if (previous && previous != &sdc_cache[cacheBlock][0])
    {
        // Applies to successful disk reads AND synthesized out-of-file data.
#ifdef GBAR3_HICODE_CACHE_MAPPING
        hic_unmapRomBlock();
#endif
        ic_invalidateAll();
        sCacheBlockToRomBlock[((u32)previous - (u32)sdc_cache) / SDC_BLOCK_SIZE] = SDC_ROM_BLOCK_INVALID;
    }
    jit_resetDynamicRomBlock(&sdc_cache[cacheBlock][0]);
    sCacheBlockToRomBlock[cacheBlock] = romBlock;
    sdc_romBlockToCacheBlock[romBlock] = &sdc_cache[cacheBlock][0];
    dc_drainWriteBuffer();
    arm_restoreIrqs(irqs);
}

static void finishFetch()
{
    // A nested reader may retire this fetch on behalf of its suspended owner.
    // Completion alone is not success: only this exact token may publish.
    if (sCurrentFetch.token->transactionComplete &&
        sCurrentFetch.token->result == FS_RESULT_SUCCESS)
    {
        publishCacheBlock(sCurrentFetch.romBlock, sCurrentFetch.cacheBlock);
    }
    sCurrentFetch.romBlock = SDC_ROM_BLOCK_INVALID;
    sCurrentFetch.cacheBlock = SDC_BLOCK_INVALID;
    sCurrentFetch.token = NULL;
    dc_drainWriteBuffer();
}

static u32 getSdSectorOfRomBlock(u32 romBlock)
{
    u32 romOffset = romBlock * SDC_BLOCK_SIZE;
    if (romOffset >= f_size(&gFile))
    {
        return 0;
    }

    FATFS* fs = gFile.obj.fs;
    u32* tbl = gFile.cltbl + 1;
    u32 csect = (UINT)(romOffset / 512 & (fs->csize - 1));
    u32 cshift = __builtin_ctz(fs->csize) + 9;
    u32 cl = (DWORD)(romOffset >> cshift);
    while (true)
    {
        u32 ncl = *tbl++;
        if (cl < ncl)
        {
            break;
        }
        cl -= ncl;
        tbl++;
    }
    u32 cluster = cl + *tbl - 2;
    u32 sector = fs->database + fs->csize * cluster;
    sector += csect;
    return sector;
}

static void fillOutOfBoundsCacheBlock(u32 romBlock, u32 cacheBlock)
{
    u32 romSize = f_size(&gFile);
    u32 powerOf2RomSize = romSize < 0x100000 ? 0x100000 : (1 << (32 - __builtin_clz(romSize - 1)));
    if (romBlock * SDC_BLOCK_SIZE < powerOf2RomSize)
    {
        memset(&sdc_cache[cacheBlock][0], 0xFF, SDC_BLOCK_SIZE);
    }
    else
    {
        for (u32 i = 0; i < SDC_BLOCK_SIZE; i += 4)
        {
            u32 address = romBlock * SDC_BLOCK_SIZE + i;
            u32 oobValue = (address >> 1) & 0xFFFF;
            *(u32 *)&sdc_cache[cacheBlock][i] = oobValue | ((oobValue + 1) << 16);
        }
    }

    publishCacheBlock(romBlock, cacheBlock);
}

/// @brief Loads a rom block to the given buffer.
/// @param romBlock Rom block index to load.
/// @param dst The destination buffer.
static void* loadRomBlock(u32 romBlock, u32 cacheBlock)
{
    u32 sector = getSdSectorOfRomBlock(romBlock);

    u32 irqs = fs_waitForCompletionOfCurrentTransaction(true);
    if (isCurrentlyFetching())
    {
        finishFetch();
    }

    void* currentCacheBlock = sdc_romBlockToCacheBlock[romBlock];
    if (currentCacheBlock && (cacheBlock == SDC_BLOCK_INVALID ||
        currentCacheBlock == &sdc_cache[cacheBlock][0]))
    {
        arm_restoreIrqs(irqs);
        return currentCacheBlock;
    }

#ifdef GBAR3_BLOCKDS
    if (cacheBlock == SDC_BLOCK_INVALID && dma_mp2kHighRing)
    {
        rememberFieldPages(romBlock);
        touchMixerTracks(); // Restore active tracks after any field priority reset.
        cacheBlock = selectClockBlock((arm_getCpsr() & 0x1F) == 0x12
            ? gSdCacheIrqForbiddenRomBlockReplacementRange : 0);
        if (cacheBlock == SDC_BLOCK_INVALID)
        {
            arm_restoreIrqs(irqs);
            return NULL;
        }
    }
#endif
    if (cacheBlock == SDC_BLOCK_INVALID)
    {
        cacheBlock = getBlockToReplace();
        if ((arm_getCpsr() & 0x1F) == 0x12)
        {
            u32 forbiddenReplacementRange = gSdCacheIrqForbiddenRomBlockReplacementRange;
            if (forbiddenReplacementRange != 0)
            {
                u32 forbiddenReplacementRangeStart = forbiddenReplacementRange & 0xFFFF;
                u32 forbiddenReplacementRangeEnd = forbiddenReplacementRange >> 16;
                while (true)
                {
                    u32 oldRomBlock = sCacheBlockToRomBlock[cacheBlock];
                    if (oldRomBlock == SDC_ROM_BLOCK_INVALID ||
                        !(forbiddenReplacementRangeStart <= oldRomBlock && oldRomBlock < forbiddenReplacementRangeEnd))
                    {
                        break;
                    }
                    cacheBlock = getBlockToReplace();
                }
            }
        }
    }
    u32 oldRomBlock = sCacheBlockToRomBlock[cacheBlock];
    if (oldRomBlock != SDC_ROM_BLOCK_INVALID)
    {
#ifdef GBAR3_HICODE_CACHE_MAPPING
        // Retire executable aliases before ARM7 can overwrite their backing.
        hic_unmapRomBlock();
#endif
        ic_invalidateAll();
        sdc_romBlockToCacheBlock[oldRomBlock] = NULL;
        sCacheBlockToRomBlock[cacheBlock] = SDC_ROM_BLOCK_INVALID;
    }
    jit_resetDynamicRomBlock(&sdc_cache[cacheBlock][0]);

    FsWaitToken waitToken;
    if (sector != 0)
    {
        fs_readCacheAlignedSectorsAsync(
            gFile.obj.fs->pdrv == DEV_FAT ? FS_DEVICE_DLDI : FS_DEVICE_DSI_SD,
            &sdc_cache[cacheBlock][0], sector,
            SDC_BLOCK_SIZE / 512, &waitToken);
        sCurrentFetch.romBlock = romBlock;
        sCurrentFetch.cacheBlock = cacheBlock;
        sCurrentFetch.token = &waitToken;
    }

    bool decreaseTabuLevel = false;
    if ((arm_getCpsr() & 0x1F) != 0x12 && sTabuLevel < 2)
    {
        sTabuBlocks[sTabuLevel++] = cacheBlock;
        decreaseTabuLevel = true;
    }

    arm_restoreIrqs(irqs);
    if (sector != 0)
    {
        irqs = fs_waitForCompletion(&waitToken, true);
        if (sCurrentFetch.romBlock == romBlock)
        {
            finishFetch();
        }
        arm_restoreIrqs(irqs);
    }
    else
    {
        fillOutOfBoundsCacheBlock(romBlock, cacheBlock);
    }

    if (decreaseTabuLevel)
    {
        sTabuLevel--;
    }

    if (sector != 0 && waitToken.result != FS_RESULT_SUCCESS)
        return NULL;
    return &sdc_cache[cacheBlock][0];
}

extern void logAddress(u32 address);

const void* sdc_tryLoadRomBlock(u32 romAddress)
{
    vm_enableNestedIrqs();
    // logAddress(romAddress);
    u32 romBlock = ((romAddress << 7) >> 7) / SDC_BLOCK_SIZE;
    void* cacheBlock = loadRomBlock(romBlock, SDC_BLOCK_INVALID);
    vm_disableNestedIrqs();
    return cacheBlock;
}

const void* sdc_loadRomBlockDirect(u32 romAddress)
{
    const void* data = sdc_tryLoadRomBlock(romAddress);
    if (!data)
        sdc_storageFault(romAddress);
    return data;
}

void* sdc_loadRomBlockForPatching(u32 romAddress)
{
    u32 romBlock = ((romAddress << 7) >> 7) / SDC_BLOCK_SIZE;
    void* data = sdc_romBlockToCacheBlock[romBlock];
    // if not loaded at all yet, or not permanent
    if (!data || (u32)data < (u32)&sdc_cache[sBlockCount][0])
    {
        if (sBlockCount == 0)
            sdc_storageFault(romAddress);
        data = loadRomBlock(romBlock, --sBlockCount);
        if (!data)
        {
            ++sBlockCount;
            sdc_storageFault(romAddress);
        }
    }
    return (void*)((u32)data + (romAddress & SDC_BLOCK_MASK));
}

void sdc_init(void)
{
    sRandomState = 0xA512ED48; // initial random seed
    sBlockCount = SDC_BLOCK_COUNT;
#ifdef GBAR3_BLOCKDS
    sHand = 0;
    memset(sdc_recent, 0, sizeof(sdc_recent));
    memset(&sField, 0, sizeof(sField));
#endif
    for (u32 i = 0; i < SDC_ROM_BLOCK_COUNT; i++)
    {
        sdc_romBlockToCacheBlock[i] = NULL;
    }
    for (u32 i = 0; i < SDC_BLOCK_COUNT; i++)
    {
        sCacheBlockToRomBlock[i] = SDC_ROM_BLOCK_INVALID;
    }

    sCurrentFetch.cacheBlock = SDC_BLOCK_INVALID;
    sCurrentFetch.romBlock = SDC_ROM_BLOCK_INVALID;
    sCurrentFetch.token = NULL;
    gSdCacheIrqForbiddenRomBlockReplacementRange = 0;
    sTabuLevel = 0;
    sTabuBlocks[0] = SDC_BLOCK_INVALID;
    sTabuBlocks[1] = SDC_BLOCK_INVALID;
    gIrqYieldingEnabled = true;

    sClusterTable[0] = sizeof(sClusterTable) / sizeof(DWORD);
    gFile.cltbl = sClusterTable;
    u32 result = f_lseek(&gFile, CREATE_LINKMAP);
    if (result != FR_OK)
    {
        logAddress(0xDEADBEEF);
        logAddress(result);
    }
}
