#include "Patches/EmeraldExpansionStartup.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <vector>

// Read a local prefix and supplied config list so the same test also inspects
// user-provided ROMs without including any ROM bytes in the repository.
int main(int argc, char** argv)
{
    if (argc < 2)
        return 1;
    std::ifstream input("prefix.bin", std::ios::binary);
    if (!input)
        return 1;
    std::vector<u8> bytes(std::istreambuf_iterator<char>{input}, {});
    RunSettings settings;
    settings.enableJit = argv[1][0] == '1';
    settings.jitPatchAddressCount = argc - 2;
    if (settings.jitPatchAddressCount)
        settings.jitPatchAddresses = std::make_unique<u32[]>(settings.jitPatchAddressCount);
    settings.selfModifyingPatchAddressCount = 1;
    settings.selfModifyingPatchAddresses = std::make_unique<u32[]>(1);
    settings.selfModifyingPatchAddresses[0] = 0x08008120;
    for (int i = 2; i < argc; ++i)
        settings.jitPatchAddresses[i-2] = std::strtoul(argv[i], nullptr, 16);
    EmeraldExpansionStartup::AdjustJitSettings(bytes.data(), bytes.size(), settings);
    if (settings.selfModifyingPatchAddressCount != 1 ||
        settings.selfModifyingPatchAddresses[0] != 0x08008120)
        return 2;
    for (u32 i = 0; i < settings.jitPatchAddressCount; ++i)
        std::printf("%08x\n", settings.jitPatchAddresses[i]);
}
