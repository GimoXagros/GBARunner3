#include "common.h"
#include <libtwl/mem/memVram.h>
#include <libtwl/mem/memNtrWram.h>
#include <libtwl/mem/memExtern.h>
#include <libtwl/sys/sysPower.h>
#include <libtwl/gfx/gfx3d.h>
#include <libtwl/gfx/gfxPalette.h>
#include <libtwl/gfx/gfx.h>
#include <libtwl/gfx/gfxBackground.h>
#include <libtwl/gfx/gfxOam.h>
#include <libtwl/gfx/gfxStatus.h>
#include <libtwl/rtos/rtosIrq.h>
#include <array>
#include <memory>
#include <string.h>
#include "cp15.h"
#include "Fat/ff.h"
#include "VirtualMachine/VirtualMachine.h"
#include "Emulator/IoRegisters.h"
#include "Core/Environment.h"
#include "Peripherals/DmaTransfer.h"
#include "Peripherals/RomGpio/RtcPersistence.h"
#include "Logger/NitroEmulatorOutputStream.h"
#include "Logger/PlainLogger.h"
#include "Logger/NullLogger.h"
#include "Save/SaveTagScanner.h"
#include "Save/Save.h"
#include "Save/FlashBus.h"
#include "Save/SaveFault.h"
#include "SdCache/SdCache.h"
#include "JitPatcher/JitCommon.h"
#include "JitPatcher/JitArm.h"
#include "JitPatcher/JitThumb.h"
#include "Peripherals/Sound/GbaSound9.h"
#include "Patches/HarvestMoonPatches.h"
#include "Patches/BadMixerPatch.h"
#include "Patches/EmeraldExpansionStartup.h"
#include "Patches/Scanline.h"
#include "Patches/UnboundCloudBurst.h"
#include "Application/Settings/AppSettingsService.h"
#include "GbaHeader.h"
#include "MemoryEmulator/MemoryLoadStore.h"
#include "GbaColorCorrection/ColorLut.h"
#include "MemoryProtectionConfiguration.h"
#include "MemoryProtectionUnit.h"
#include "MemoryEmulator/RomDefs.h"
#include "Application/GbaDisplayConfigurationService.h"
#include "Application/GbaBorderService.h"
#include "Application/SplashScreen.h"
#include "Patches/PatchSwi.h"
#include "Patches/SelfModifyingPatches.h"
#include "Emulator/BootAnimationSkip.h"
#include "MemoryEmulator/Arm/ArmDispatchTable.h"
#include "VirtualMachine/VMUndefinedArmTable.h"
#include "MemoryEmulator/HiCodeCacheMapping.h"
#include "VirtualMachine/VMNestedIrq.h"
#include "arm9Clock.h"
#include "Peripherals/RomGpio/RomGpio.h"
#include "Peripherals/RomGpio/RtcFault.h"

#define DEFAULT_ROM_FILE_PATH           "/rom.gba"
#define BIOS_FILE_PATH                  "/_gba/bios.bin"
#define SETTINGS_FILE_PATH              "/_gba/gbarunner3.json"
#define GAME_SETTINGS_FILE_PATH_FORMAT  "/_gba/configs/%c%c%c%c%02X.json"

#define BOOT_EWRAM [[gnu::section(".ewram"), gnu::noinline]]

[[gnu::section(".ewram.bss")]]
FATFS gFatFs;
[[gnu::section(".ewram.bss")]]
FIL gFile;
[[gnu::section(".ewram.bss")]]
GbaHeader gRomHeader;

[[gnu::section(".vramhi.bss")]]
u32 gGbaBios[16 * 1024 / 4] alignas(256);

/// @brief Opcodes returned by bios reads.
u32 memu_biosOpcodes[4]
{
    0xE25EF004, // MEMU_BIOS_OPCODE_ID_IRQ_ENTRY
    0xE129F000, // MEMU_BIOS_OPCODE_ID_RESET
    0xE55EC002, // MEMU_BIOS_OPCODE_ID_IRQ_EXIT
    0xE3A02004  // MEMU_BIOS_OPCODE_ID_SWI_EXIT
};

static NitroEmulatorOutputStream sIsNitroOutput;
[[gnu::section(".ewram.bss")]]
static PlainLogger sPlainLogger { LogLevel::All, &sIsNitroOutput };
static NullLogger sNullLogger;
ILogger* gLogger;
static SplashScreen* sSplashScreen;

BOOT_EWRAM static void setupLogger()
{
    if (Environment::IsIsNitroEmulator())
        gLogger = &sPlainLogger;
    else
        gLogger = &sNullLogger;
}

BOOT_EWRAM static bool mountDldi()
{
    FRESULT res = f_mount(&gFatFs, "fat:", 1);
    if (res != FR_OK)
    {
        gLogger->Log(LogLevel::Error, "Mounting dldi failed\n");
        return false;
    }
    f_chdrive("fat:");
    return true;
}

BOOT_EWRAM static bool mountDsiSd()
{
    FRESULT res = f_mount(&gFatFs, "sd:", 1);
    if (res != FR_OK)
    {
        gLogger->Log(LogLevel::Error, "Mounting DSi sd failed\n");
        return false;
    }
    f_chdrive("sd:");
    return true;
}

[[maybe_unused]] BOOT_EWRAM static bool mountAgbSemihosting()
{
    FRESULT res = f_mount(&gFatFs, "pc:", 1);
    if (res != FR_OK)
    {
        gLogger->Log(LogLevel::Error, "Mounting agb semihosting failed\n");
        return false;
    }
    f_chdrive("pc:");
    return true;
}

BOOT_EWRAM static void loadGbaBios()
{
    memset(&gFile, 0, sizeof(gFile));
    f_open(&gFile, BIOS_FILE_PATH, FA_OPEN_EXISTING | FA_READ);
    UINT br;
    f_read(&gFile, gGbaBios, 16 * 1024, &br);
    f_close(&gFile);
}

static constexpr auto sBiosRelocations = std::to_array<u16>
({
    0x027C, 0x0AB8, 0x0ABC, 0x0AC4, 0x0ACC, 0x0ADC,
    0x0AE0, 0x0AE4, 0x0AEC, 0x0AF0, 0x0B0C, 0x0B2C,
    0x1430, 0x16F8, 0x16FC, 0x1700, 0x1788, 0x1924,
    0x1D64, 0x1D6C, 0x1D80, 0x1D84, 0x1D90, 0x1D9C,
    0x23A4, 0x2624, 0x26C0, 0x2C14, 0x30AC, 0x37D4,
    0x37D8, 0x37E0, 0x37E4, 0x381C, 0x3820, 0x3824,
    0x3828, 0x38A0, 0x38A4, 0x38A8, 0x38AC, 0x38B0,
    0x390C, 0x3910, 0x3914, 0x3918, 0x391C, 0x3920,
    0x3924, 0x3984, 0x3988, 0x398C, 0x3990, 0x3994,
    0x3998, 0x399C, 0x39C4, 0x39C8, 0x39CC
});

BOOT_EWRAM static void relocateGbaBios()
{
    const u32 base = (u32)gGbaBios;
    //swi table
    for (int i = 0; i < 43; i++)
        gGbaBios[(0x01C8 >> 2) + i] += base;
    *(vu16*)(((u8*)gGbaBios) + 0x868) = 0; // prevent address check fail
    for (int i = 0; i < 38; i++)
        gGbaBios[(0x3738 >> 2) + i] += base;
    for (u16 address : sBiosRelocations)
        gGbaBios[address >> 2] += base;
}

BOOT_EWRAM static void applyBiosVmPatches()
{
    gGbaBios[0x0024 >> 2] = 0xE1E0009C; // mrs r12, spsr
    gGbaBios[0x0028 >> 2] = 0xE1A0009E; // mrs lr, cpsr
    gGbaBios[0x005C >> 2] = 0xE1C9009C; // msr spsr_cf, r12
    gGbaBios[0x0064 >> 2] = 0xEE64008E; // subs pc, lr, #4
    gGbaBios[0x007C >> 2] = 0x01A0009C; // mrseq r12, cpsr
    gGbaBios[0x0084 >> 2] = 0x0189009C; // msreq cpsr_cf, r12
    gGbaBios[0x0090 >> 2] = 0xE1890090; // msr cpsr_cf, r0
    gGbaBios[0x00D4 >> 2] = 0xE1890090; // msr cpsr_cf, r0
    gGbaBios[0x00E4 >> 2] = 0xE1890090; // msr cpsr_cf, r0
    gGbaBios[0x00F0 >> 2] = 0xE1C9009E; // msr spsr_cf, lr
    gGbaBios[0x00F8 >> 2] = 0xE1890090; // msr cpsr_cf, r0
    gGbaBios[0x0104 >> 2] = 0xE1C9009E; // msr spsr_cf, lr
    gGbaBios[0x010C >> 2] = 0xE1890090; // msr cpsr_cf, r0
    gGbaBios[0x013C >> 2] = 0xEE64008E; // subs pc, lr, #4
    gGbaBios[0x0150 >> 2] = 0xE1E0009B; // mrs r11, spsr
    gGbaBios[0x0160 >> 2] = 0xE189009B; // msr cpsr_cf, r11
    gGbaBios[0x0178 >> 2] = 0xE189009C; // msr cpsr_cf, r12
    gGbaBios[0x0180 >> 2] = 0xE1C9009B; // msr spsr_cf, r11
    gGbaBios[0x0188 >> 2] = 0xEE64000E; // movs pc, lr
    gGbaBios[0x0388 >> 2] = 0xE189009C; // msr cpsr_cf, r12
}

BOOT_EWRAM static void applyBiosJitPatches()
{
    gGbaBios[0x00DC >> 2] = 0xE1B0009E; // bx lr (jump to rom)
    gGbaBios[0x0134 >> 2] = 0xEE800090; // ldr pc, [r0, #-4] (jump to irq handler)
}

BOOT_EWRAM static u32 loadGbaRom(const char* romPath)
{
    UINT br;
    memset(&gFile, 0, sizeof(gFile));
    f_open(&gFile, romPath, FA_OPEN_EXISTING | FA_READ);
    sdc_init();
    f_read(&gFile, &gRomHeader, sizeof(GbaHeader), &br);
    UINT linearBytes = 0;
    if (f_lseek(&gFile, ROM_LINEAR_GBA_ADDRESS - 0x08000000) != FR_OK ||
        f_read(&gFile, (void*)ROM_LINEAR_DS_ADDRESS, ROM_LINEAR_SIZE, &linearBytes) != FR_OK)
        linearBytes = 0;

    irq_identifyScanline(reinterpret_cast<const u8*>(ROM_LINEAR_DS_ADDRESS), linearBytes);
    // Unbound v2.1.1.1 mixer, including the PCM writer and VBlank DMA restart.
    const bool highRing = linearBytes == ROM_LINEAR_SIZE && gRomHeader.gameCode == GAMECODE("BPRE") &&
        RtcPersistence::CalculateFnv1a(reinterpret_cast<const u8*>(ROM_LINEAR_DS_ADDRESS) + 0x1DC020,
                                     0xCAC) == 0x2F6E1997;
    dma_mp2kHighRing = highRing ? MP2K_HIGH_RING : 0;
    UnboundCloudBurst::TryRelocate(gFile, gRomHeader.gameCode, reinterpret_cast<u8*>(ROM_LINEAR_DS_ADDRESS), linearBytes);
    HarvestMoonPatches().TryApplyPatches(gRomHeader.gameCode);
    if (BadMixerPatch().TryApplyPatch())
    {
        gLogger->Log(LogLevel::Debug, "Bad mixer patch applied\n");
    }
    return linearBytes;
}

BOOT_EWRAM static void disableSramReads(void)
{
    memu_setLoad8Handler(0xE, memu_load8Undefined);
    memu_setLoad8Handler(0xF, memu_load8Undefined);
    memu_setLoad16Handler(0xE, memu_load16Undefined);
    memu_setLoad16Handler(0xF, memu_load16Undefined);
    memu_setLoad32Handler(0xE, memu_load32Undefined);
    memu_setLoad32Handler(0xF, memu_load32Undefined);
}

BOOT_EWRAM static void disableSramWrites(void)
{
    memu_setStore8Handler(0xE, memu_store8Undefined);
    memu_setStore8Handler(0xF, memu_store8Undefined);
    memu_setStore16Handler(0xE, memu_store16Undefined);
    memu_setStore16Handler(0xF, memu_store16Undefined);
    memu_setStore32Handler(0xE, memu_store32Undefined);
    memu_setStore32Handler(0xF, memu_store32Undefined);
}

// Returns whether the guest executes the original FLASH1M driver.
BOOT_EWRAM static bool handleSave(const char* savePath)
{
    const auto& gameSettings = gAppSettingsService.GetAppSettings().gameSettings;
    if (gameSettings.saveType == GbaSaveType::None)
    {
        gLogger->Log(LogLevel::Debug, "Save Type: None\n");
        disableSramReads();
        disableSramWrites();
        return false;
    }

    u32 tagRomAddress;
    const SaveTypeInfo* saveTypeInfo = SaveTagScanner().FindSaveTag(&gFile, &sdc_cache[0][0], tagRomAddress);
    
    // FLASH1M tags identify capacity only. Let the original guest routines
    // talk to the emulated cartridge without searching or modifying them.
    if (saveTypeInfo && (saveTypeInfo->type == SAVE_TYPE_FLASH1M_V102 ||
                         saveTypeInfo->type == SAVE_TYPE_FLASH1M_V103))
    {
        if (!sav_initializeSave(saveTypeInfo, savePath))
            sav_persistenceFault();
        flash_busReset();
        for (u32 region = 0xE; region <= 0xF; ++region)
        {
            memu_setLoad8Handler(region, memu_load8FlashBus);
            memu_setLoad16Handler(region, memu_load16FlashBus);
            memu_setLoad32Handler(region, memu_load32FlashBus);
            memu_setStore8Handler(region, memu_store8FlashBus);
            memu_setStore16Handler(region, memu_store16FlashBus);
            memu_setStore32Handler(region, memu_store32FlashBus);
        }
        return true;
    }

    if (saveTypeInfo)
    {
        gLogger->Log(LogLevel::Debug, "%s\n", saveTypeInfo->tag);
        if (saveTypeInfo->patchFunc)
        {
            if (!saveTypeInfo->patchFunc(saveTypeInfo, &gFile, tagRomAddress, &sdc_cache[0][0]))
            {
                gLogger->Log(LogLevel::Error, "Save patching failed\n");
            }
        }

        if ((saveTypeInfo->type & SAVE_TYPE_MASK) == SAVE_TYPE_EEPROM)
        {
            disableSramReads();
        }
        if ((saveTypeInfo->type & SAVE_TYPE_MASK) == SAVE_TYPE_EEPROM ||
            (saveTypeInfo->type & SAVE_TYPE_MASK) == SAVE_TYPE_FLASH)
        {
            disableSramWrites();
        }
    }

    if (!sav_initializeSave(saveTypeInfo, savePath))
    {
        sav_persistenceFault();
    }
    return false;
}

BOOT_EWRAM
static std::unique_ptr<char[]> createSidecarPath(const char* romPath, const char* newExtension)
{
    const size_t romPathLength = strlen(romPath);
    const size_t extensionLength = strlen(newExtension);
    auto resultPath = std::make_unique<char[]>(romPathLength + extensionLength + 1);
    memcpy(resultPath.get(), romPath, romPathLength + 1);

    char* fileName = strrchr(resultPath.get(), '/');
    fileName = fileName ? fileName + 1 : resultPath.get();
    char* backslash = strrchr(fileName, '\\');
    if (backslash)
        fileName = backslash + 1;

    char* extension = strrchr(fileName, '.');
    strcpy(extension ? extension : resultPath.get() + romPathLength, newExtension);
    return resultPath;
}

extern "C" void logAddress(u32 address)
{
    gLogger->Log(LogLevel::Trace, "0x%X\n", address);
}

BOOT_EWRAM static bool shouldMountDsiSd(int argc, char* argv[])
{
    if (!Environment::IsDsiMode())
        return false;

    if (argc == 0)
        return true;

    if (argv[0][0] == 'f' && argv[0][1] == 'a' && argv[0][2] == 't' && argv[0][3] == ':')
        return false;

    return true;
}

BOOT_EWRAM static void applyGameJitPatches()
{
    gLogger->Log(LogLevel::Debug, "Applying game JIT patches...\n");

    const auto& runSettings = gAppSettingsService.GetAppSettings().runSettings;
    for (u32 i = 0; i < runSettings.jitPatchAddressCount; ++i)
    {
        u32 jitPatchAddress = runSettings.jitPatchAddresses[i];
        if (jitPatchAddress >= 0x08000000u && jitPatchAddress < 0x0A000000u)
        {
            gLogger->Log(LogLevel::Debug, "0x%08X\n", jitPatchAddress);
            if (jitPatchAddress >= ROM_LINEAR_GBA_ADDRESS && jitPatchAddress < ROM_LINEAR_END_GBA_ADDRESS)
            {
                jit_processArmInstruction(reinterpret_cast<u32*>(jitPatchAddress - ROM_LINEAR_GBA_ADDRESS + ROM_LINEAR_DS_ADDRESS));
            }

            jit_processArmInstruction(static_cast<u32*>(sdc_loadRomBlockForPatching(jitPatchAddress)));
        }
    }
}

#ifdef GBAR3_BLOCKDS
extern "C" void patch_mixerPublish();
extern "C" void patch_mixerSlot();
extern "C" void patch_soundModeByte();

extern "C" const u8 patch_mixerDispatch[64];

// The IWRAM mixer rewrites the interpolation instructions for each voice.
// Expand its three variants once in cacheable, read-only executable padding.
constexpr u32 mixerEntry = ROM_LINEAR_DS_ADDRESS + 0x1B8000;
constexpr u32 mixerStride = 0x140;
constexpr u32 mixerPublish = 0x77E;
constexpr u32 mixerSlot = 0x1DC072;
constexpr u32 mixerMode = 0x1DD64E;
static_assert(sizeof(patch_mixerDispatch) + 3 * mixerStride <= SDC_BLOCK_SIZE);

// FLASH1M leaves the original save driver intact. The remaining boot
// patches have pinned data pages, except for the mixer SWIs and loops.
// Keep those executable-only changes out of ROM data reads.
extern "C" BOOT_EWRAM void sdc_mapLinearData(bool directFlash)
{
    if (!directFlash || dma_mp2kHighRing != MP2K_PUBLISHED_RING || jit_isEnabled())
        return;
    for (u32 page = 0; page < ROM_LINEAR_SIZE / SDC_BLOCK_SIZE; ++page)
    {
        if (sdc_romBlockToCacheBlock[page] || page == mixerPublish / SDC_BLOCK_SIZE ||
            page == mixerSlot / SDC_BLOCK_SIZE || page == mixerMode / SDC_BLOCK_SIZE ||
            page == (mixerEntry - ROM_LINEAR_DS_ADDRESS) / SDC_BLOCK_SIZE)
            continue;
        sdc_romBlockToCacheBlock[page] = reinterpret_cast<void*>(ROM_LINEAR_DS_ADDRESS + page * SDC_BLOCK_SIZE);
    }
}

static constexpr u32 armBranch(u32 from, u32 to)
{
    return 0xEA000000u | (((to - from - 8) >> 2) & 0xFFFFFF);
}

extern "C" u32* const memu_romHitReturns[6];
extern "C" void memu_markRomHit();

// Only the verified mixer uses CLOCK. Leave the hot paths for other ROMs alone.
extern "C" BOOT_EWRAM void memu_enableRomHitTracking()
{
    for (auto* site : memu_romHitReturns)
    {
        const u32 branch = armBranch(reinterpret_cast<u32>(site), reinterpret_cast<u32>(memu_markRomHit));
        *site = (*site & 0xF0000000u) | (branch & 0x0FFFFFFFu);
    }
}

extern "C" BOOT_EWRAM void patch_buildMixerLoops(const u8* code)
{
    auto* out = reinterpret_cast<u8*>(mixerEntry);
    memcpy(out, patch_mixerDispatch, sizeof(patch_mixerDispatch));
    for (u32 variant = 0; variant < 3; ++variant)
    {
        const u8* ops = code + 0x25C + 24 * variant;
        auto* loop = out + sizeof(patch_mixerDispatch) + mixerStride * variant;
        memcpy(loop, code + 0x100, mixerStride - 4);
        for (u32 i = 0; i < 8; ++i)
        {
            auto* lane = loop + 12 + (i / 4) * 0x98 + (i % 4) * 0x24;
            memcpy(lane, ops, 8);
            memcpy(lane + 12, ops + 8, 16);
        }
        auto* back = reinterpret_cast<u32*>(loop + mixerStride - 4);
        *back = armBranch(reinterpret_cast<u32>(back), 0x0300634C);
    }
}

BOOT_EWRAM static void installMixerLoops()
{
    constexpr u32 source = 0x0880DDF0; // copied by the game to 0x03006110
    const auto* padding = reinterpret_cast<const u8*>(mixerEntry);
    for (u32 i = 0; i < sizeof(patch_mixerDispatch) + 3 * mixerStride; ++i)
        if (padding[i] != 0xFF)
            return;

    alignas(4) u8 code[0x2A4];
    const auto previousOffset = f_tell(&gFile);
    UINT read = 0;
    const bool loaded = f_lseek(&gFile, source - ROM_LINEAR_GBA_ADDRESS) == FR_OK &&
        f_read(&gFile, code, sizeof(code), &read) == FR_OK && read == sizeof(code);
    if (f_lseek(&gFile, previousOffset) != FR_OK || !loaded ||
        RtcPersistence::CalculateFnv1a(code, sizeof(code)) != 0x20AA4BAD)
        return;

    auto* patch = static_cast<u32*>(sdc_loadRomBlockForPatching(0x0880DEAC));
    if (*patch != 0xE59F2194)
        return;
    patch_buildMixerLoops(code);
    *patch = armBranch(0x030061CC, mixerEntry);
    dc_flushRange(patch, sizeof(*patch));
}

BOOT_EWRAM static void installMixerPatches()
{
    const auto& settings = gAppSettingsService.GetAppSettings().runSettings;
    if (!dma_mp2kHighRing)
        return;

    auto* rom = reinterpret_cast<u8*>(ROM_LINEAR_DS_ADDRESS);
    auto& publish = *reinterpret_cast<u16*>(rom + mixerPublish);
    auto& slot = *reinterpret_cast<u16*>(rom + mixerSlot);
    auto& mode = *reinterpret_cast<u16*>(rom + mixerMode);
    if (publish != 0x4910 || slot != 0x7904 || mode != 0x6028 ||
        RtcPersistence::CalculateFnv1a(rom + 0x724, 0xA8) != 0x66FE4BD1 ||
        RtcPersistence::CalculateFnv1a(rom + 0x1DD63C, 0x300) != 0xC2C8720F)
        return;

    dma_mp2kHighRing = MP2K_PUBLISHED_RING;
    memu_enableRomHitTracking();
    if (settings.enableRomInstructionCache)
        installMixerLoops();
    // Only the executable mirror needs the SWIs. Leave ROM data reads intact.
    publish = 0xDFA0 + patch_addSwiPatch(reinterpret_cast<void*>(patch_mixerPublish));
    slot = 0xDFA0 + patch_addSwiPatch(reinterpret_cast<void*>(patch_mixerSlot));
    mode = 0xDFA0 + patch_addSwiPatch(reinterpret_cast<void*>(patch_soundModeByte));

    // The Thumb scanner stops at a patch SWI. Seed all return paths.
    if (settings.enableJit && !(settings.jitPatchAddresses && settings.jitPatchAddressCount))
    {
        jit_processThumbBlock(&publish + 1);
        jit_processThumbBlock(&slot + 1);
        jit_processThumbBlock(&mode + 1);
        jit_processThumbBlock(reinterpret_cast<u16*>(rom + 0x1DD6C2));
    }
}
#endif

BOOT_EWRAM static void setupJit()
{
    jit_init();
#ifdef GBAR3_BLOCKDS
    installMixerPatches();
#endif

    const auto& runSettings = gAppSettingsService.GetAppSettings().runSettings;
    if (runSettings.enableJit)
    {
        if (runSettings.jitPatchAddresses && runSettings.jitPatchAddressCount > 0)
        {
            // manual jit patches
            applyGameJitPatches();
            jit_disable();
        }
        else
        {
            // jit enabled
            applyBiosJitPatches();
        }
    }
    else
    {
        // jit disabled
        jit_disable();
    }
}

static void setupWramInstructionCache(bool directFlash)
{
    const auto& runSettings = gAppSettingsService.GetAppSettings().runSettings;
    // Original flash drivers copy different Thumb loops to the same IWRAM
    // stack address. The instruction fetch and the abort decoder must see
    // the same halfword after the guest replaces a loop.
    mpu_setRegionInstructionCacheEnable(MPU_REGION_GBA_IWRAM, runSettings.enableWramInstructionCache && !directFlash);
    mpu_setRegionInstructionCacheEnable(MPU_REGION_GBA_EWRAM, runSettings.enableWramInstructionCache);
}

static void setupRomInstructionCache()
{
    const auto& runSettings = gAppSettingsService.GetAppSettings().runSettings;
    mpu_setRegionInstructionCacheEnable(MPU_REGION_MAIN_MEMORY_GBA_ROM, runSettings.enableRomInstructionCache);
}

static void setupIWramDataCache(bool directFlash)
{
    const auto& runSettings = gAppSettingsService.GetAppSettings().runSettings;
    mpu_setRegionDataCacheEnable(MPU_REGION_GBA_IWRAM, runSettings.enableIWramDataCache && !directFlash);
    mpu_setRegionDataBufferability(MPU_REGION_GBA_IWRAM, false);
}

static void setupEWramDataCache()
{
    const auto& runSettings = gAppSettingsService.GetAppSettings().runSettings;
    mpu_setRegionDataCacheEnable(MPU_REGION_GBA_EWRAM, runSettings.enableEWramDataCache);
    mpu_setRegionDataBufferability(MPU_REGION_GBA_EWRAM, false);
}

static void setupArm9Clock()
{
    if (Environment::IsDsiMode())
    {
        const auto& runSettings = gAppSettingsService.GetAppSettings().runSettings;
        ScfgArm9Clock arm9Clock = runSettings.forceDSModeArm9ClockSpeed
            ? ScfgArm9Clock::Nitro67MHz    // Force DS mode clock if true
            : ScfgArm9Clock::Twl134MHz;

        scfg_setArm9Clock(arm9Clock);
    }
}

BOOT_EWRAM static void loadGameSpecificSettings(u32 linearBytes)
{
    auto path = std::make_unique<char[]>(128);
    mini_snprintf(path.get(), 128, GAME_SETTINGS_FILE_PATH_FORMAT,
        gRomHeader.gameCode & 0xFF, (gRomHeader.gameCode >> 8) & 0xFF,
        (gRomHeader.gameCode >> 16) & 0xFF, gRomHeader.gameCode >> 24,
        gRomHeader.softwareVersion);

    if (gAppSettingsService.TryLoadAppSettings(path.get()))
    {
        gLogger->Log(LogLevel::Debug, "Loaded game specific settings from %s\n", path.get());
    }
    EmeraldExpansionStartup::AdjustJitSettings(
        reinterpret_cast<const u8*>(ROM_LINEAR_DS_ADDRESS), linearBytes,
        gAppSettingsService.GetAppSettings().runSettings);
}

[[gnu::interrupt("IRQ")]]
static void splashScreenIrqHandler()
{
    rtos_ackIrqMask(RTOS_IRQ_VBLANK);
    if (sSplashScreen)
    {
        sSplashScreen->VBlank();
    }
}

BOOT_EWRAM static void startSplashScreenAnimation()
{
    REG_IME = 0;
    rtos_setIrqMask(0);

    // Set the irq vector (at a mirror address to keep GCC happy)
    *(vu32*)0x01000018 = 0xE51FF004; // ldr pc,= splashScreenIrqHandler
    *(vu32*)0x0100001C = (u32)splashScreenIrqHandler;

    rtos_setIrqMask(RTOS_IRQ_VBLANK);
    rtos_ackIrqMask(~0u);
    REG_IME = 1;
    gfx_setVBlankIrqEnabled(true);
    arm_enableIrqs();
}

BOOT_EWRAM static void waitSplashScreenAnimation()
{
    while (!sSplashScreen->IsFinished())
    {
        arm_waitForInterrupt();
    }
}

BOOT_EWRAM static void stopSplashScreenAnimation()
{
    arm_disableIrqs();
    REG_IME = 0;
    gfx_setVBlankIrqEnabled(false);
    rtos_setIrqMask(0);
    rtos_ackIrqMask(~0u);

    *(vu32*)0x01000018 = 0xEAFFFFFE; // b .
    *(vu32*)0x0100001C = 0xEAFFFFFE; // b .
}

extern u32 hicodeUndefinedData[];

extern "C" void gbaRunnerMain(int argc, char* argv[])
{
    heap_init();

    REG_DISPCNT = 0x10000;
    REG_DISPCNT_SUB = 0x10000;
    GFX_PLTT_BG_SUB[0] = 0;

    vm_nestedIrqLevel = 1; // prevent enabling nested irqs during initialization

    sSplashScreen = new SplashScreen();
    sSplashScreen->Initialize();

    mem_setVramBMapping(MEM_VRAM_AB_MAIN_BG_40000);
    mem_setVramCMapping(MEM_VRAM_C_LCDC);
    mem_setVramDMapping(MEM_VRAM_D_LCDC);
    // these are already mapped by bootstrap
    // mem_setVramEMapping(MEM_VRAM_E_MAIN_BG_00000);
    // mem_setVramFMapping(MEM_VRAM_FG_MAIN_OBJ_00000);
    // mem_setVramGMapping(MEM_VRAM_FG_MAIN_OBJ_04000);
    mem_setNtrWramMapping(MEM_NTR_WRAM_ARM9, MEM_NTR_WRAM_ARM9);
    mem_setVramHMapping(MEM_VRAM_H_LCDC);
    mem_setVramIMapping(MEM_VRAM_I_LCDC);
    sys_set3DGeometryEnginePower(true); // enable geometry engine to generate gx fifo irq
    REG_GXSTAT = 0; // gx fifo irqs must be off

    Environment::Initialize();
    setupLogger();

    mem_setMainMemoryPriority(EXMEMCNT_MAIN_MEM_PRIO_ARM7);

    startSplashScreenAnimation();

    bool mountResult;
    if (shouldMountDsiSd(argc, argv))
        mountResult = mountDsiSd();
    else
        mountResult = mountDldi();

    if (!mountResult)
    {
        GFX_PLTT_BG_MAIN[0] = 0x1F << 10;
        while (1);
    }

    // if (Environment::SupportsAgbSemihosting())
        // mountAgbSemihosting();

    gAppSettingsService.TryLoadAppSettings(SETTINGS_FILE_PATH);

    patch_resetSwiPatches();
    loadGbaBios();
    relocateGbaBios();
    applyBiosVmPatches();
    const char* romPath = argc > 1 ? argv[1] : DEFAULT_ROM_FILE_PATH;
    const u32 linearBytes = loadGbaRom(romPath);
    auto savePath = createSidecarPath(romPath, ".sav");
    auto rtcStatePath = createSidecarPath(romPath, ".g3rtc");
    auto rtcTempPath = createSidecarPath(romPath, ".g3rtc.tmp");
    auto rtcBackupPath = createSidecarPath(romPath, ".g3rtc.bak");
    auto rtcV2StatePath = createSidecarPath(romPath, ".g3rtc2");
    auto rtcV2TempPath = createSidecarPath(romPath, ".g3rtc2.tmp");
    auto rtcV2BackupPath = createSidecarPath(romPath, ".g3rtc2.bak");
    const RtcPersistence::Identity rtcIdentity
    {
        gRomHeader.gameCode,
        static_cast<u32>(f_size(&gFile)),
        RtcPersistence::CalculateFnv1a(&gRomHeader, sizeof(gRomHeader))
    };
    loadGameSpecificSettings(linearBytes);
    sav_initializeFileWriteScheduler();
    // Block legacy/conflicting RTC state before save initialization can create
    // or extend the game's .sav file, and before VM execution starts.
    const auto rtcLoadStatus = gRomGpio.LoadRtcState(
        rtcStatePath.get(), rtcTempPath.get(), rtcBackupPath.get(),
        rtcV2StatePath.get(), rtcV2TempPath.get(), rtcV2BackupPath.get(), rtcIdentity);
    if (rtcLoadStatus != RtcPersistence::LoadStatus::Ready &&
        rtcLoadStatus != RtcPersistence::LoadStatus::FreshInitialized)
        rtc_persistenceFault(rtcLoadStatus);
    const bool directFlash = handleSave(savePath.get());
    SelfModifyingPatches().ApplyPatches(gAppSettingsService.GetAppSettings().runSettings);

    waitSplashScreenAnimation();
    stopSplashScreenAnimation();
    delete sSplashScreen;
    sSplashScreen = nullptr;

    const auto& displaySettings = gAppSettingsService.GetAppSettings().displaySettings;
    gGbaDisplayConfigurationService.ApplyDisplaySettings(displaySettings);
    if (displaySettings.enableCenterAndMask)
    {
        gGbaBorderService.SetupBorder(displaySettings.borderImage, gRomHeader.gameCode);
    }

    // Do not clear ewram before we read argv
    memset((void*)0x02000000, 0, 256 * 1024);
    memset((void*)0x03000000, 0, 32 * 1024);
    memset((void*)GFX_BG_MAIN, 0, 64 * 1024);
    memset((void*)((u32)GFX_BG_MAIN + 0x40000), 0, 128 * 1024); // vram B
    memset((void*)GFX_OBJ_MAIN, 0, 32 * 1024);
    memset(emu_ioRegisters, 0, sizeof(emu_ioRegisters));
    memu_initializeArmDispatchTable();
    if (dma_mp2kHighRing)
        memu_enableMixerFetch();
    vm_initializeUndefinedArmTable();
    setupJit();
    dma_init();
    gbas_init();
    gRomGpio.Initialize((rio_registers_t*)sdc_loadRomBlockForPatching(RIO_GBA_ADDRESS));
#ifdef GBAR3_BLOCKDS
    sdc_mapLinearData(directFlash);
#endif
    dc_flushRange((void*)ROM_LINEAR_DS_ADDRESS, ROM_LINEAR_SIZE);
    dc_flushRange(gGbaBios, sizeof(gGbaBios));
    ic_invalidateAll();
    setupWramInstructionCache(directFlash);
    setupRomInstructionCache();
    setupIWramDataCache(directFlash);
    setupEWramDataCache();
    setupArm9Clock();

    hic_initialize();
    vm_nestedIrqLevel = 0;  // restore nested irq level
    rtos_setIrqMask(RTOS_IRQ_VBLANK);
    rtos_ackIrqMask(~0u);
    REG_IME = 1;
    gfx_setVBlankIrqEnabled(true);
    const auto& runSettings = gAppSettingsService.GetAppSettings().runSettings;
    VirtualMachine virtualMachine
    {
        runSettings.skipBiosIntro ? (void*)&emu_resetVectorSkipBootAnimation : &gGbaBios[0],
        &gGbaBios[0x140 >> 2],
        &gGbaBios[0x128 >> 2]
    };
    context_t runContext { };
    virtualMachine.Run(&runContext);
    while (true);
}
