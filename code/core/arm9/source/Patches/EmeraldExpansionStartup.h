#pragma once
#include "Application/Settings/RunSettings.h"

namespace EmeraldExpansionStartup
{
    // Only replace the standard BPEE startup list. A recognized expansion
    // with an unknown startup uses the existing dynamic JIT instead.
    void AdjustJitSettings(const u8* rom, u32 loadedBytes, RunSettings& settings);
}
