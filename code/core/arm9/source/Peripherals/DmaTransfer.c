#include "common.h"
#ifdef GBAR3_BLOCKDS
#include <ndsabi.h>
#endif
#include <string.h>
#include <libtwl/gfx/gfxStatus.h>
#include "Emulator/IoRegisters.h"
#include "VirtualMachine/VMDtcm.h"
#include "MemCopy.h"
#include "GbaIoRegOffsets.h"
#include "SdCache/SdCache.h"
#include "MemoryEmulator/HiCodeCacheMapping.h"
#include "Peripherals/Sound/GbaSound9.h"
#include "VirtualMachine/VMNestedIrq.h"
#include "GbaDma.h"
#include "MemoryEmulator/RomDefs.h"
#include "DmaTransfer.h"

DTCM_DATA dma_state_t dma_state;
// This BSS lives in LCDC VRAM, where byte stores are ignored.
u32 dma_mp2kHighRing;
static u32 sSoundRingEnd[3];
enum { HIGH_FRAME_BYTES = 448, HIGH_RING_BYTES = 3 * HIGH_FRAME_BYTES };

void dma_immTransfer16(u32 src, u32 dst, u32 byteCount, int srcStep, int dstStep);
void dma_immTransfer32(u32 src, u32 dst, u32 byteCount, int srcStep, int dstStep);

extern void dma_immTransferSafe16(u32 src, u32 dst, u32 byteCount, int srcStep, int dstStep);
extern void dma_immTransferSafe16BadSrc(u32 dst, u32 byteCount, int dstStep);
extern void dma_immTransferSafe32(u32 src, u32 dst, u32 byteCount, int srcStep, int dstStep);
extern void dma_immTransferSafe32BadSrc(u32 dst, u32 byteCount, int dstStep);

extern u32 dma_transferRegister;
extern s8 dma_stepTable[4];

extern u32 emu_hblankDmaSkipInstruction;
extern u32 emu_hblankDmaJumpInstructions[4];

static u32 hblankDmaSkipInstruction;
static u32 hblankDmaSkipDuringVblankInstruction;
static u32 hblankDmaJumpInstructions[4];

extern u32 emu_vblankDmaJumpInstruction;
extern u32 emu_vblankDmaJumpInstructions[4];

static u32 vblankDmaJumpInstruction;
static u32 vblankDmaJumpInstructions[4];

extern u32 emu_soundDma1JumpInstruction;
extern u32 emu_soundDma2JumpInstruction;

static u32 soundDma1JumpInstruction;
static u32 soundDma2JumpInstruction;

static inline void updateHBlankIrqForChannelStop(void)
{
    if (!(dma_state.dmaFlags & DMA_FLAG_HBLANK_MASK))
    {
        emu_hblankDmaSkipInstruction = hblankDmaSkipInstruction;
        vm_forcedIrqMask &= ~(1 << 1);
        u32 gbaDispStat = *(u16*)&emu_ioRegisters[4];
        if (!(gbaDispStat & (1 << 4)))
        {
            gfx_setHBlankIrqEnabled(false);
        }
    }
}

static inline void updateForVBlankChannelStop(void)
{
    if (!(dma_state.dmaFlags & DMA_FLAG_VBLANK_MASK))
    {
        emu_vblankDmaJumpInstruction = 0;
    }
}

static inline void updateArm7IrqForChannelStop(void)
{
    if (!(dma_state.dmaFlags & DMA_FLAG_SOUND_MASK))
    {
        vm_forcedIrqMask &= ~(1 << 16); // arm7 irq
    }
}

static inline void triggerDmaIrqIfEnabled(int channel, u32 control)
{
    if (control & GBA_DMA_CONTROL_IRQ)
    {
        vm_emulatedIfImeIe |= 1 << (8 + channel);
    }
}

static inline int getSrcStep(u32 control)
{
    return dma_stepTable[(control >> GBA_DMA_CONTROL_SRC_STEP_SHIFT) & GBA_DMA_CONTROL_SRC_STEP_MASK];
}

static inline int getDstStep(u32 control)
{
    return dma_stepTable[(control >> GBA_DMA_CONTROL_DST_STEP_SHIFT) & GBA_DMA_CONTROL_DST_STEP_MASK];
}

ITCM_CODE void dma_dmaTransfer(int channel)
{
    GbaDmaChannel* dmaIoBase = (GbaDmaChannel*)&emu_ioRegisters[GBA_REG_OFFS_DMA0SAD + channel * 0xC];
    u32 control = dmaIoBase->control;
    u32 count = dmaIoBase->count;
    if (count == 0)
        count = 0x10000;
    u32 byteCount;
    if (control & GBA_DMA_CONTROL_32BIT)
        byteCount = count << 2;
    else
        byteCount = count << 1;
    int srcStep = getSrcStep(control);
    u32 src = dma_state.channels[channel].curSrc;
    dma_state.channels[channel].curSrc += srcStep * byteCount;
    int dstStep = getDstStep(control);
    u32 dst;
    if (((control >> GBA_DMA_CONTROL_DST_STEP_SHIFT) & GBA_DMA_CONTROL_DST_STEP_MASK) != GBA_DMA_CONTROL_DST_STEP_RELOAD)
    {
        dst = dma_state.channels[channel].curDst;
        dma_state.channels[channel].curDst += dstStep * byteCount;
    }
    else
    {
        // reload
        dst = dmaIoBase->dst;
        dma_state.channels[channel].curDst = dst;
    }
    if (src >= 0x08000000 && src < 0x0E000000)
    {
        // rom always forces increment
        srcStep = 1;
    }
    if (control & GBA_DMA_CONTROL_32BIT)
        dma_immTransfer32(src, dst, byteCount, srcStep, dstStep);
    else
        dma_immTransfer16(src, dst, byteCount, srcStep, dstStep);
    triggerDmaIrqIfEnabled(channel, control);
    if (!(control & GBA_DMA_CONTROL_REPEAT))
    {
        dmaIoBase->control = control & ~GBA_DMA_CONTROL_ENABLED;
        dma_state.dmaFlags &= ~DMA_FLAG_HBLANK(channel);
        dma_state.dmaFlags &= ~DMA_FLAG_VBLANK(channel);
        updateHBlankIrqForChannelStop();
        updateForVBlankChannelStop();
        emu_hblankDmaJumpInstructions[channel] = 0;
        emu_vblankDmaJumpInstructions[channel] = 0;
    }
}

void dma_init(void)
{
    memset(sSoundRingEnd, 0, sizeof(sSoundRingEnd));
    memset(&dma_state, 0, sizeof(dma_state));

    hblankDmaSkipDuringVblankInstruction = emu_hblankDmaSkipInstruction;
    hblankDmaSkipInstruction = (hblankDmaSkipDuringVblankInstruction & ~0xF0000000) | 0xE0000000; // always condition
    hblankDmaJumpInstructions[0] = emu_hblankDmaJumpInstructions[0];
    hblankDmaJumpInstructions[1] = emu_hblankDmaJumpInstructions[1];
    hblankDmaJumpInstructions[2] = emu_hblankDmaJumpInstructions[2];
    hblankDmaJumpInstructions[3] = emu_hblankDmaJumpInstructions[3];

    // Initially no hblank dma is enabled. Replace the instructions with nops.
    emu_hblankDmaSkipInstruction = hblankDmaSkipInstruction;
    emu_hblankDmaJumpInstructions[0] = 0;
    emu_hblankDmaJumpInstructions[1] = 0;
    emu_hblankDmaJumpInstructions[2] = 0;
    emu_hblankDmaJumpInstructions[3] = 0;

    vblankDmaJumpInstruction = emu_vblankDmaJumpInstruction;
    vblankDmaJumpInstructions[0] = emu_vblankDmaJumpInstructions[0];
    vblankDmaJumpInstructions[1] = emu_vblankDmaJumpInstructions[1];
    vblankDmaJumpInstructions[2] = emu_vblankDmaJumpInstructions[2];
    vblankDmaJumpInstructions[3] = emu_vblankDmaJumpInstructions[3];

    // Initially no vblank dma is enabled. Replace the instructions with nops.
    emu_vblankDmaJumpInstruction = 0;
    emu_vblankDmaJumpInstructions[0] = 0;
    emu_vblankDmaJumpInstructions[1] = 0;
    emu_vblankDmaJumpInstructions[2] = 0;
    emu_vblankDmaJumpInstructions[3] = 0;

    soundDma1JumpInstruction = emu_soundDma1JumpInstruction;
    soundDma2JumpInstruction = emu_soundDma2JumpInstruction;

    // Initially no sound dma is enabled. Replace the instructions with nops.
    emu_soundDma1JumpInstruction = 0;
    emu_soundDma2JumpInstruction = 0;
}

ITCM_CODE static u32 translateAddress(u32 address)
{
    switch (address >> 24)
    {
        case 2:
            address &= ~0x00FC0000;
            break;
        case 3:
            address &= ~0x00FF8000;
            break;
        case 5:
        case 7:
            address &= ~0x00FFFC00;
            break;
        case 6:
        {
            address &= ~0x00FE0000;
            if (!(address & 0x10000))
            {
                break;
            }

            if (address & 0x4000)
            {
                address += 0x003F0000;
            }
            else
            {
                u32 dispCnt = emu_ioRegisters[GBA_REG_OFFS_DISPCNT];
                if ((dispCnt & 7) < 3 || address & 0x8000)
                {
                    address += 0x003F0000;
                }
            }
            break;
        }
    }
    return address;
}

ITCM_CODE static u32 dmaIoBaseToChannel(const GbaDmaChannel* dmaIoBase)
{
    u32 regOffset = (u32)dmaIoBase - (u32)emu_ioRegisters;
    return (regOffset - GBA_REG_OFFS_DMA0SAD) / (GBA_REG_OFFS_DMA1SAD - GBA_REG_OFFS_DMA0SAD);
}

static inline void dma_immTransferRomSrc(u32 src, u32 dst, u32 byteCount, bool dma32)
{
    u8* dstPtr = (u8*)dst;
    do
    {
        const void* cacheBlock = sdc_getRomBlock(src);
#ifdef GBAR3_BLOCKDS
        sdc_touch(cacheBlock);
#endif
        u32 offset = src & SDC_BLOCK_MASK;
        u32 remainingInBlock = SDC_BLOCK_SIZE - offset;
        if (remainingInBlock > byteCount)
            remainingInBlock = byteCount;
        if (dma32)
            mem_copy32((const u8*)cacheBlock + offset, dstPtr, remainingInBlock);
        else
            mem_copy16((const u8*)cacheBlock + offset, dstPtr, remainingInBlock);
        src += remainingInBlock;
        dstPtr += remainingInBlock;
        byteCount -= remainingInBlock;
    } while (byteCount > 0);
}

static inline bool fastDmaSourceAllowed(u32 srcRegion)
{
    return 0b0011111111001100 & (1 << srcRegion);
}

static inline bool fastDmaDestinationAllowed(u32 dstRegion)
{
    u32 mask = 0b0000000011001100;
    if ((emu_ioRegisters[GBA_REG_OFFS_DISPCNT] & 7) >= 3)
    {
        mask &= ~(1 << 6);
    }

    return mask & (1 << dstRegion);
}

#ifdef GBAR3_BLOCKDS
// A map reset can fill all 96 KiB in a single guest callback. Only tile
// modes map these two spans directly, with no palette or shadow writes.
[[gnu::section(".ewram"), gnu::noinline]]
static void dma_fillOrTransfer16(u32 src, u32 dst, u32 byteCount, int srcStep, int dstStep)
{
    if (srcStep == 0 && dstStep == 1 && byteCount && !((dst | byteCount) & 3) &&
        (src - 0x02000000 < 0x40000 || src - 0x03000000 < 0x8000) &&
        dst - 0x06000000 < 0x18000 && (emu_ioRegisters[GBA_REG_OFFS_DISPCNT] & 7) < 3 &&
        byteCount <= (dst < 0x06010000 ? 0x06010000 : 0x06018000) - dst)
    {
        const u32 value = *(const u16*)src;
        dma_transferRegister = value | (value << 16);
        __ndsabi_wordset4((void*)translateAddress(dst), byteCount, dma_transferRegister);
        return;
    }
    dma_immTransferSafe16(src, dst, byteCount, srcStep, dstStep);
}
#endif

ITCM_CODE void dma_immTransfer16(u32 src, u32 dst, u32 byteCount, int srcStep, int dstStep)
{
    src &= ~1;
    dst &= ~1;
    if (src < 0x02000000)
    {
        dma_immTransferSafe16BadSrc(dst, byteCount, dstStep);
        return;
    }
    u32 srcRegion = src >> 24;
    u32 srcEnd = src + byteCount;
    u32 srcEndRegion = srcEnd >> 24;
    u32 dstRegion = dst >> 24;
    int difference = dst - src;
    if (difference < 0)
        difference = -difference;
    u32 dsDst = translateAddress(dst);
    u32 dsDstEnd = translateAddress(dst + (byteCount - 1) * dstStep);
    if (srcStep <= 0 || dsDstEnd != dsDst + (byteCount - 1) ||
        !fastDmaSourceAllowed(srcRegion) || !fastDmaDestinationAllowed(dstRegion) ||
        srcRegion != srcEndRegion || difference < 32)
    {
#ifdef GBAR3_BLOCKDS
        dma_fillOrTransfer16(src, dst, byteCount, srcStep, dstStep);
#else
        dma_immTransferSafe16(src, dst, byteCount, srcStep, dstStep);
#endif
        return;
    }
    if (src >= 0x08000000)
    {
        dma_immTransferRomSrc(src, dsDst, byteCount, false);
    }
    else
    {
        src = translateAddress(src);
        mem_copy16((void*)src, (void*)dsDst, byteCount);
    }
    u32 last = ((u16*)dsDst)[(byteCount >> 1) - 1];
    dma_transferRegister = last | (last << 16);
}

ITCM_CODE void dma_immTransfer32(u32 src, u32 dst, u32 byteCount, int srcStep, int dstStep)
{
    src &= ~3;
    dst &= ~3;
    if (src < 0x02000000)
    {
        dma_immTransferSafe32BadSrc(dst, byteCount, dstStep);
        return;
    }
    u32 srcRegion = src >> 24;
    u32 srcEnd = src + byteCount;
    u32 srcEndRegion = srcEnd >> 24;
    u32 dstRegion = dst >> 24;
    int difference = dst - src;
    if (difference < 0)
        difference = -difference;
    u32 dsDst = translateAddress(dst);
    u32 dsDstEnd = translateAddress(dst + (byteCount - 1) * dstStep);
    if (srcStep <= 0 || dsDstEnd != dsDst + (byteCount - 1) ||
        !fastDmaSourceAllowed(srcRegion) || !fastDmaDestinationAllowed(dstRegion) ||
        srcRegion != srcEndRegion || difference < 32)
    {
        dma_immTransferSafe32(src, dst, byteCount, srcStep, dstStep);
        return;
    }
    if (src >= 0x08000000)
    {
        dma_immTransferRomSrc(src, dsDst, byteCount, true);
    }
    else
    {
        src = translateAddress(src);
        mem_copy32((void*)src, (void*)dsDst, byteCount);
    }
    dma_transferRegister = ((u32*)dsDst)[(byteCount >> 2) - 1];
}

ITCM_CODE static void dmaStop(int channel, GbaDmaChannel* dmaIoBase)
{
    dma_state.dmaFlags &= ~DMA_FLAG_HBLANK(channel);
    dma_state.dmaFlags &= ~DMA_FLAG_VBLANK(channel);
    dma_state.dmaFlags &= ~DMA_FLAG_SOUND(channel);
    updateHBlankIrqForChannelStop();
    updateArm7IrqForChannelStop();
    updateForVBlankChannelStop();
    emu_hblankDmaJumpInstructions[channel] = 0;
    emu_vblankDmaJumpInstructions[channel] = 0;
    if (channel == 1)
    {
        emu_soundDma1JumpInstruction = 0;
    }
    else if (channel == 2)
    {
        emu_soundDma2JumpInstruction = 0;
    }
}

ITCM_CODE static void dmaStartHBlank(int channel, GbaDmaChannel* dmaIoBase, u32 value)
{
    u32 src = dmaIoBase->src;
    if ((src >= ROM_LINEAR_DS_ADDRESS && src < ROM_LINEAR_END_DS_ADDRESS))
        return;
    dmaIoBase->control = value;
    dma_state.dmaFlags |= DMA_FLAG_HBLANK(channel);
    vm_forcedIrqMask |= 1 << 1; // hblank irq
    gfx_setHBlankIrqEnabled(true);
    dma_state.channels[channel].curSrc = src;
    dma_state.channels[channel].curDst = dmaIoBase->dst;
    emu_hblankDmaSkipInstruction = hblankDmaSkipDuringVblankInstruction;
    emu_hblankDmaJumpInstructions[channel] = hblankDmaJumpInstructions[channel];
}

ITCM_CODE static void dmaStartVBlank(int channel, GbaDmaChannel* dmaIoBase, u32 value)
{
    u32 src = dmaIoBase->src;
    if ((src >= ROM_LINEAR_DS_ADDRESS && src < ROM_LINEAR_END_DS_ADDRESS))
        return;
    dmaIoBase->control = value;
    dma_state.dmaFlags |= DMA_FLAG_VBLANK(channel);
    dma_state.channels[channel].curSrc = src;
    dma_state.channels[channel].curDst = dmaIoBase->dst;
    emu_vblankDmaJumpInstruction = vblankDmaJumpInstruction;
    emu_vblankDmaJumpInstructions[channel] = vblankDmaJumpInstructions[channel];
}

#ifdef GBAR3_BLOCKDS
// [0] holds the producer index (bit 8 = completed). [1..3] each have
// independent DMA1 and DMA2 credits. Both sides update these with IRQs masked.
vu32 dma_mixerSlots[4];
static u32 sPriming;

// Grow a bounded reserve only in pauses already present in both streams.
// Fresh DMA always advances once. Late requests drain the reserve first.
// Cap added latency at two mixer frames.
// The extra slot accepts a fresh burst before the oldest one is consumed.
enum { RESERVE_BURSTS = 2 * (HIGH_FRAME_BYTES / 16) + 1 };
typedef struct { u32 words[4]; } SoundBurst;
typedef struct
{
    unsigned head, tail;
    bool quiet;
    SoundBurst bursts[RESERVE_BURSTS];
} SoundReserve;

[[gnu::section(".ewram.bss")]] static SoundReserve sReserve[2];

[[gnu::section(".ewram")]]
void dma_resetSoundReserve(unsigned index)
{
    sReserve[index].tail = sReserve[index].head;
    sReserve[index].quiet = false;
}

static inline unsigned nextBurst(unsigned index)
{
    return index + 1 == RESERVE_BURSTS ? 0 : index + 1;
}

[[gnu::section(".ewram"), gnu::noinline]]
static void dma_outputHigh(u32 src, unsigned channel)
{
    SoundReserve* q = &sReserve[channel - 1];
    if (src)
    {
        SoundBurst* tail = &q->bursts[q->tail];
        memcpy(tail, (const void*)src, sizeof(*tail));
        dma_transferRegister = tail->words[3];
        q->quiet = !(tail->words[0] | tail->words[1] | tail->words[2] | tail->words[3]);
        q->tail = nextBurst(q->tail);
    }

    const SoundBurst* pcm = &q->bursts[q->head];
    gbas_direct_channel_t* out = &gGbaSoundShared.directChannels[channel - 1];
    unsigned pos = out->writeOffset;
    if (pos <= 4)
        memcpy(&out->fifo[pos], pcm, sizeof(*pcm));
    else
        for (unsigned i = 0; i < 4; ++i)
            out->fifo[(pos + i) & 7] = pcm->words[i];
    asm volatile("" ::: "memory");
    out->writeOffset = (pos + 4) & 7;
    q->head = nextBurst(q->head);

    if (src && q->quiet && sReserve[2 - channel].quiet &&
        dma_state.channels[1].curSrc + 0x630 == dma_state.channels[2].curSrc &&
        nextBurst(sReserve[0].tail) != sReserve[0].head &&
        nextBurst(sReserve[1].tail) != sReserve[1].head)
    {
        for (unsigned i = 0; i < 2; ++i)
        {
            SoundReserve* r = &sReserve[i];
            r->bursts[r->tail] = (SoundBurst){0};
            r->tail = nextBurst(r->tail);
            r->quiet = false;
        }
    }
}

[[gnu::section(".ewram"), gnu::noinline]]
#else
inline
#endif
static void dmaSoundBurst(unsigned channel, u32 src, int step, u32 control)
{
    const u32 end = sSoundRingEnd[channel];
    const u32 base = end - HIGH_RING_BYTES;
    u32 next = src + step * 16;
#ifdef GBAR3_BLOCKDS
    // During MP2K rearm a pending sound request can see the temporary
    // immediate word transfer. It must consume the same queue and credit.
    const bool rearming = control == 0x8440 && dma_mp2kHighRing == MP2K_PUBLISHED_RING;
#else
    const bool rearming = false;
#endif
    if (end && (control == 0xB600 || rearming))
    {
#ifdef GBAR3_BLOCKDS
        if (dma_mp2kHighRing == MP2K_PUBLISHED_RING && src - base < HIGH_RING_BYTES && !(src & 15))
        {
            const unsigned slot = 1 + (src - base) / HIGH_FRAME_BYTES;
            const u32 bit = 1u << channel;
            // At startup leave one extra completed slot for a late mix.
            if ((sPriming & bit) && (dma_mixerSlots[2] & bit))
                sPriming &= ~bit;
            if ((sPriming & bit) || !(dma_mixerSlots[slot] & bit))
            {
                const SoundReserve* q = &sReserve[channel - 1];
                if (!(sPriming & bit) && q->head != q->tail)
                {
                    dma_outputHigh(0, channel);
                    return;
                }
                // The guest can stop mixing for several frames on map load.
                // Drain the last sample smoothly without replaying old PCM.
                gbas_direct_channel_t* out = &gGbaSoundShared.directChannels[channel - 1];
                unsigned pos = out->writeOffset;
                int sample = (s32)out->fifo[(pos - 1) & 7] >> 24;
                for (int i = 15; i >= 0; --i)
                    ((u8*)out->fifo)[(pos * 4 + 15 - i) & 31] = (sample * i) >> 4;
                out->writeOffset = (pos + 4) & 7;
                return;
            }
            if (next == base + slot * HIGH_FRAME_BYTES)
                dma_mixerSlots[slot] = dma_mixerSlots[slot] & ~bit;
            dma_state.channels[channel].curSrc = next == end ? base : next;
            dma_outputHigh(src, channel);
            return;
        }
#endif
        if (next == end)
            next = base;
    }
    dma_state.channels[channel].curSrc = next;
    dma_immTransferSafe32(src, dma_state.channels[channel].curDst, 16, step, 0);
}

ITCM_CODE void dma_dmaSound(u32 channel)
{
    dc_drainWriteBuffer();

    gbas_direct_channel_t* directChannel;
    GbaDmaChannel* dmaIoBase;
    if (channel == 1)
    {
        directChannel = &gGbaSoundShared.directChannels[0];
        dmaIoBase = (GbaDmaChannel*)&emu_ioRegisters[GBA_REG_OFFS_DMA1SAD];
    }
    else
    {
        directChannel = &gGbaSoundShared.directChannels[1];
        dmaIoBase = (GbaDmaChannel*)&emu_ioRegisters[GBA_REG_OFFS_DMA2SAD];
    }

    dc_invalidateLine(&directChannel->dmaRequest);
    if (!directChannel->dmaRequest)
        return;

    u32 control = dmaIoBase->control;
    u32 src = dma_state.channels[channel].curSrc;
    int srcStep = getSrcStep(control);
    if (__builtin_expect(src >= 0x02000000, true))
    {
        dmaSoundBurst(channel, src, srcStep, control);
    }

    directChannel->dmaRequest = false;
    dc_drainWriteBuffer();

    triggerDmaIrqIfEnabled(channel, control);
    if (__builtin_expect(!(control & GBA_DMA_CONTROL_REPEAT), false))
    {
        dmaIoBase->control = control & ~GBA_DMA_CONTROL_ENABLED;
        dma_state.dmaFlags &= ~DMA_FLAG_SOUND(channel);
        updateArm7IrqForChannelStop();
        if (channel == 1)
        {
            emu_soundDma1JumpInstruction = 0;
        }
        else if (channel == 2)
        {
            emu_soundDma2JumpInstruction = 0;
        }
    }
}

// Called with IRQs masked while FatFs owns the storage transaction. Only
// canonical guest work RAM and the corresponding sound FIFO may participate.
// dma_dmaSound consumes an actual ARM7 request and retains normal DMA effects.
[[gnu::section(".ewram")]] void dma_serviceResidentSoundRequests(void)
{
    for (unsigned channel = 1; channel <= 2; ++channel)
    {
        if (!(dma_state.dmaFlags & DMA_FLAG_SOUND(channel)))
            continue;
        const u32 fifo = 0x04000000 + GBA_REG_OFFS_FIFO_A + 4 * (channel - 1);
        if (dma_state.channels[channel].curDst != fifo)
            continue;
        const GbaDmaChannel* io = (const GbaDmaChannel*)&emu_ioRegisters[GBA_REG_OFFS_DMA0SAD + channel * 12];
        const u32 first = dma_state.channels[channel].curSrc & ~3u;
        const u32 last = first + 12 * getSrcStep(io->control);
        const bool ewram = first - 0x02000000u < 0x40000 && last - 0x02000000u < 0x40000;
        const bool iwram = first - 0x03000000u < 0x8000 && last - 0x03000000u < 0x8000;
        if (ewram || iwram)
            dma_dmaSound(channel);
    }
}

// The mixer fills one 448-byte slot per VBlank. Play the preceding slot
// so reads cannot race the writer when a ROM fetch stalls the guest.
[[gnu::section(".ewram"), gnu::noinline]]
static void dmaStartSound(int channel, GbaDmaChannel* dmaIoBase, u32 value)
{
    dmaIoBase->control = value;
    dma_state.dmaFlags |= DMA_FLAG_SOUND(channel);
    vm_forcedIrqMask |= 1 << 16; // arm7 irq
    const u32 src = dmaIoBase->src;
    const u32 next = dma_state.channels[channel].curSrc;
    const u32 end = sSoundRingEnd[channel];
    sSoundRingEnd[channel] = 0;
    dma_state.channels[channel].curSrc = src;
    dma_state.channels[channel].curDst = dmaIoBase->dst;
    if (dma_mp2kHighRing && value == 0xB600 &&
        src == 0x0203E650 + (channel - 1) * 0x630 &&
        dmaIoBase->dst == 0x040000A0 + (channel - 1) * 4 &&
        *(vu32*)0x03007FF0 == 0x0203E300 && *(vu32*)0x0203E300 - 0x68736D53u <= 1 &&
        *(vu8*)0x0203E30B == 3 && *(vu32*)0x0203E310 == HIGH_FRAME_BYTES)
    {
        // Keep the exact reader phase across the guest's periodic rearm.
        const bool active = end == src + HIGH_RING_BYTES && next - src < HIGH_RING_BYTES;
#ifdef GBAR3_BLOCKDS
        if (dma_mp2kHighRing == MP2K_PUBLISHED_RING)
        {
            if (active && !((next - src) & 15))
                dma_state.channels[channel].curSrc = next;
            else
            {
                sPriming |= 1u << channel;
                dma_resetSoundReserve(channel - 1);
            }
        }
        else
#endif
        {
            const u32 anchor = src + HIGH_RING_BYTES - HIGH_FRAME_BYTES;
            dma_state.channels[channel].curSrc = active && next >= anchor ? next : anchor;
        }
        sSoundRingEnd[channel] = src + HIGH_RING_BYTES;
    }

    if (channel == 1)
    {
        emu_soundDma1JumpInstruction = soundDma1JumpInstruction;
    }
    else
    {
        emu_soundDma2JumpInstruction = soundDma2JumpInstruction;
    }

    gGbaSoundShared.directChannels[channel - 1].dmaRequest = false;
    dc_drainWriteBuffer();
}

ITCM_CODE static void dmaStartSpecial(int channel, GbaDmaChannel* dmaIoBase, u32 value)
{
    u32 src = dmaIoBase->src;
    if ((src >= ROM_LINEAR_DS_ADDRESS && src < ROM_LINEAR_END_DS_ADDRESS))
        return;
    switch (channel)
    {
        case 0:
            break;
        case 1:
        case 2:
            dmaStartSound(channel, dmaIoBase, value);
            break;
        case 3:
            break;
    }
}

ITCM_CODE static void dmaStartImmediate(int channel, GbaDmaChannel* dmaIoBase, u32 control)
{
    u32 count = dmaIoBase->count;
    if (count == 0)
        count = 0x10000;
    u32 src = dmaIoBase->src;
    if (src >= ROM_LINEAR_DS_ADDRESS && src < ROM_LINEAR_END_DS_ADDRESS)
    {
        // assume this is a pc-relative rom address
        src = src + ROM_LINEAR_GBA_ADDRESS - ROM_LINEAR_DS_ADDRESS;
    }
    u32 dst = dmaIoBase->dst;
    bool irqYieldingState = vm_disableIrqYielding();
    if (channel == 3)
    {
        vm_enableNestedIrqs();
    }
    int srcStep = getSrcStep(control);
    if (src >= 0x08000000 && src < 0x0E000000)
    {
        // rom always forces increment
        srcStep = 1;
    }
    int dstStep = getDstStep(control);
    if (control & GBA_DMA_CONTROL_32BIT)
    {
        sdc_setIrqForbiddenReplacementRange((u32)src, count << 2);
        dma_immTransfer32(src, dst, count << 2, srcStep, dstStep);
    }
    else
    {
        sdc_setIrqForbiddenReplacementRange((u32)src, count << 1);
        dma_immTransfer16(src, dst, count << 1, srcStep, dstStep);
    }
    sdc_resetIrqForbiddenReplacementRange();
    if (channel == 3)
    {
        vm_disableNestedIrqs();
    }
    triggerDmaIrqIfEnabled(channel, control);
    vm_restoreIrqYielding(irqYieldingState);
}

ITCM_CODE static void dmaStart(int channel, GbaDmaChannel* dmaIoBase, u32 control)
{
    dmaIoBase->control = control & ~GBA_DMA_CONTROL_ENABLED;
    if (control & GBA_DMA_CONTROL_ROM_DREQ)
        return; // rom dreq
    switch ((control >> GBA_DMA_CONTROL_MODE_SHIFT) & GBA_DMA_CONTROL_MODE_MASK)
    {
        case GBA_DMA_CONTROL_MODE_IMMEDIATE:
        {
            dmaStartImmediate(channel, dmaIoBase, control);
            break;
        }
        case GBA_DMA_CONTROL_MODE_VBLANK:
        {
            dmaStartVBlank(channel, dmaIoBase, control);
            break;
        }
        case GBA_DMA_CONTROL_MODE_HBLANK:
        {
            dmaStartHBlank(channel, dmaIoBase, control);
            break;
        }
        case GBA_DMA_CONTROL_MODE_SPECIAL:
        {
            dmaStartSpecial(channel, dmaIoBase, control);
            break;
        }
    }
}

ITCM_CODE void dma_CntHStore16(GbaDmaChannel* dmaIoBase, u32 value)
{
#ifdef GBAR3_HICODE_CACHE_MAPPING
    hic_unmapRomBlock();
#endif
    ic_invalidateAll();
    int channel = dmaIoBaseToChannel(dmaIoBase);
    u32 oldCnt = dmaIoBase->control;
    if (!((oldCnt ^ value) & GBA_DMA_CONTROL_ENABLED))
    {
        // no change in start/stop
        dmaIoBase->control = value;
    }
    else if (!(value & GBA_DMA_CONTROL_ENABLED))
    {
        // dma was stopped
        dmaIoBase->control = value;
        dmaStop(channel, dmaIoBase);
    }
    else
    {
        // dma was started
        dmaStart(channel, dmaIoBase, value);
    }
}
