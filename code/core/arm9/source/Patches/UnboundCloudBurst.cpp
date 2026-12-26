#include "UnboundCloudBurst.h"
#include "GbaHeader.h"
#include "MemoryEmulator/RomDefs.h"
#include "Peripherals/RomGpio/RtcPersistence.h"
#include "SdCache/SdCache.h"
#include <cstring>
#include <memory>

namespace
{
    constexpr u32 callback = 0x01ECEDAC;
    constexpr u32 registration = 0x01ECFD74;
    constexpr u32 destination = 0x001B9780;
    constexpr u32 callbackSize = 172; // Original Thumb code and its literal pool.
    constexpr u32 callOffset = 0x2C;
    constexpr u32 veneerOffset = 0xAE;
    constexpr u32 targetOffset = 0xB4;
    constexpr u32 relocatedSize = targetOffset + sizeof(u32);
    constexpr u32 divide = 0x001E460C;
    constexpr u32 delta = veneerOffset - (callOffset + 4);
    static_assert(delta < (1 << 22) && (delta & 1) == 0);
    static_assert((callback & SDC_BLOCK_MASK) + callbackSize <= SDC_BLOCK_SIZE);
    static_assert((destination & SDC_BLOCK_MASK) + relocatedSize <= SDC_BLOCK_SIZE);

    [[gnu::section(".ewram"), gnu::noinline]]
    bool readAt(FIL& rom, u32 offset, void* data, UINT size)
    {
        UINT count = 0;
        return f_lseek(&rom, offset) == FR_OK &&
               f_read(&rom, data, size, &count) == FR_OK && count == size;
    }

    [[gnu::section(".ewram"), gnu::noinline]]
    bool isPadding(const u8* bytes)
    {
        for (u32 i = 0; i < relocatedSize; ++i)
            if (bytes[i] != 0xFF)
                return false;
        return true;
    }

    [[gnu::section(".ewram"), gnu::noinline]]
    bool readKnownCallback(FIL& rom, u16* copy)
    {
        auto page = std::make_unique<u8[]>(SDC_BLOCK_SIZE);
#ifdef GBAR3_BLOCKDS
        // This build uses the project's nonthrowing array allocator.
        if (!page)
            return false;
#endif
        if (!readAt(rom, callback & ~SDC_BLOCK_MASK, page.get(), SDC_BLOCK_SIZE) ||
            RtcPersistence::CalculateFnv1a(page.get(), SDC_BLOCK_SIZE) != 0x2C7E7E3C)
            return false;

        std::memcpy(copy, page.get() + (callback & SDC_BLOCK_MASK), callbackSize);
        if (copy[callOffset / 2] != 0xF7C7 || copy[callOffset / 2 + 1] != 0xF84F)
            return false;

        if (!readAt(rom, registration & ~SDC_BLOCK_MASK, page.get(), SDC_BLOCK_SIZE))
            return false;
        // Korean and English v2.1.1.1 differ at one word in this page.
        const u32 hash = RtcPersistence::CalculateFnv1a(page.get(), SDC_BLOCK_SIZE);
        if (hash != 0x94714E64 && hash != 0x9A28C35E)
            return false;

        // Includes the original Thumb veneer and its literal (0x081E460D).
        return readAt(rom, 0x01E95E7A, page.get(), 42) &&
               RtcPersistence::CalculateFnv1a(page.get(), 42) == 0x24F03936;
    }
}

[[gnu::section(".ewram"), gnu::noinline]]
void UnboundCloudBurst::TryRelocate(FIL& rom, u32 gameCode, u8* linearRom, u32 loadedBytes)
{
    if (gameCode != GAMECODE("BPRE") || f_size(&rom) != 0x02000000 || loadedBytes != ROM_LINEAR_SIZE ||
        !isPadding(linearRom + destination) ||
        RtcPersistence::CalculateFnv1a(linearRom + divide, 120) != 0x54145DBB ||
        linearRom[0x1E40AC] != 0xF7 || linearRom[0x1E40AD] != 0x46)
        return;

    alignas(4) u16 copy[relocatedSize / sizeof(u16)];
    const auto previousOffset = f_tell(&rom);
    const bool recognized = readKnownCallback(rom, copy);
    if (f_lseek(&rom, previousOffset) != FR_OK || !recognized)
        return;

    // Both blocks must survive eviction. Keep the visible guest pointer unchanged
    // until the executable mirror and the ROM data alias contain the finished code.
    auto* cacheCopy = static_cast<u8*>(sdc_loadRomBlockForPatching(ROM_LINEAR_GBA_ADDRESS + destination));
    auto* callbackPointer = static_cast<u32*>(sdc_loadRomBlockForPatching(ROM_LINEAR_GBA_ADDRESS + registration));
    if (!isPadding(cacheCopy) || *callbackPointer != ROM_LINEAR_GBA_ADDRESS + callback + 1)
        return;

    // Retain the two-instruction veneer and its r3 write before the original
    // division, including its zero-divisor path. The literals stay word aligned.
    std::memset(copy + callbackSize / 2, 0xFF, relocatedSize - callbackSize);
    copy[callOffset / 2] = 0xF000 | ((delta >> 12) & 0x7FF);
    copy[callOffset / 2 + 1] = 0xF800 | ((delta >> 1) & 0x7FF);
    copy[veneerOffset / 2] = 0x4B01;     // ldr r3, [pc, #4]
    copy[veneerOffset / 2 + 1] = 0x4718; // bx r3
    const u32 divideThumb = ROM_LINEAR_GBA_ADDRESS + divide + 1;
    std::memcpy(copy + targetOffset / 2, &divideThumb, sizeof(divideThumb));
    std::memcpy(linearRom + destination, copy, relocatedSize);
    std::memcpy(cacheCopy, copy, relocatedSize);
    dc_flushRange(cacheCopy, relocatedSize);
    *callbackPointer = ROM_LINEAR_GBA_ADDRESS + destination + 1;
    dc_flushRange(callbackPointer, sizeof(*callbackPointer));
}
