#pragma once
#include "common.h"
#include "Fat/ff.h"

namespace UnboundCloudBurst
{
    void TryRelocate(FIL& rom, u32 gameCode, u8* linearRom, u32 loadedBytes);
}
