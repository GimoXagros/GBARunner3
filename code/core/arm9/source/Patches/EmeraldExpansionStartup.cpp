// Adapted from SeppNel's RHHEXP startup scan in Gericom/GBARunner3#213.
#include "EmeraldExpansionStartup.h"
#include "MemoryEmulator/RomDefs.h"
#include <algorithm>
#include <array>
#include <cstring>

namespace
{
    constexpr u32 headerOffset = 0x204;
    [[gnu::section(".ewram.rodata")]] constexpr char magic[] = "RHHEXP";
    [[gnu::section(".ewram.rodata")]] constexpr std::array<u32, 8> originalAddresses = {
        0x08000208, 0x08000214, 0x08000258, 0x0800034C,
        0x08000358, 0x08000378, 0x08000384, 0x08000394
    };
    // Emerald crt0 sets IRQ/System mode, saves status on IRQ entry, and
    // restores CPSR and SPSR before returning. Require its known sequence.
    [[gnu::section(".ewram.rodata")]] constexpr std::array<u32, 8> statusTransfers = {
        0xE129F000, 0xE129F000, 0xE14F0000, 0xE10F3000,
        0xE129F003, 0xE10F3000, 0xE129F003, 0xE169F000
    };

    u32 readWord(const u8* ptr)
    {
        u32 word;
        std::memcpy(&word, ptr, sizeof(word));
        return word;
    }

    [[gnu::section(".ewram"), gnu::noinline]]
    bool findStartup(const u8* rom, u32 size, std::array<u32, 8>& addresses)
    {
        const u32 entry = readWord(rom);
        // Only a forward unconditional ARM B can reach crt0 past the header.
        if ((entry & 0xFF800000) != 0xEA000000)
            return false;
        const u32 start = 8 + (entry & 0x007FFFFF) * 4;
        if (start < headerOffset + sizeof(magic) - 1 || start >= size)
            return false;

        const u32 words = std::min<u32>(size - start, 0x400) / sizeof(u32);
        u32 count = 0;
        for (u32 i = 0; i < words; ++i)
        {
            const u32 offset = start + i * sizeof(u32);
            const u32 instruction = readWord(rom + offset);
            if (instruction == 0xE12FFF1E) // bx lr, end of IntrMain
                return count == addresses.size() && addresses.back() + 4 == ROM_LINEAR_GBA_ADDRESS + offset;
            if ((instruction & 0x0FBF0FFF) == 0x010F0000 || // mrs
                (instruction & 0x0FB0FFF0) == 0x0120F000 || // msr register
                (instruction & 0x0FB0F000) == 0x0320F000)   // msr immediate
            {
                if (count == addresses.size() || instruction != statusTransfers[count])
                    return false;
                addresses[count++] = ROM_LINEAR_GBA_ADDRESS + offset;
            }
        }
        return false;
    }
}

[[gnu::section(".ewram"), gnu::noinline]]
void EmeraldExpansionStartup::AdjustJitSettings(const u8* rom, u32 loadedBytes, RunSettings& settings)
{
    if (loadedBytes < headerOffset + sizeof(magic) - 1 || !settings.enableJit ||
        std::memcmp(rom + 0xAC, "BPEE", 4) != 0 ||
        std::memcmp(rom + headerOffset, magic, sizeof(magic) - 1) != 0 ||
        settings.jitPatchAddressCount != originalAddresses.size() || !settings.jitPatchAddresses ||
        !std::equal(originalAddresses.begin(), originalAddresses.end(), settings.jitPatchAddresses.get()))
    {
        return;
    }

    std::array<u32, 8> relocated;
    if (findStartup(rom, std::min<u32>(loadedBytes, ROM_LINEAR_SIZE), relocated))
    {
        std::copy(relocated.begin(), relocated.end(), settings.jitPatchAddresses.get());
    }
    else
    {
        settings.jitPatchAddresses.reset();
        settings.jitPatchAddressCount = 0;
    }
}
