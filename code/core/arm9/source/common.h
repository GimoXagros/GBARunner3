#pragma once
#include <nds/ndstypes.h>
#include <stddef.h>

#ifdef GBAR3_BLOCKDS
// gbarunner9.ld places dispatch tables by object name at fixed offsets.
#undef DTCM_DATA
#define DTCM_DATA __attribute__((section(".dtcm")))
#undef ITCM_CODE
#define ITCM_CODE __attribute__((section(".itcm"), long_call))
#undef ITCM_DATA
#define ITCM_DATA __attribute__((section(".itcm")))
#endif

typedef u16 bool16;

#ifdef __cplusplus

#include "Logger/ILogger.h"
#include "Core/Heap/GlobalHeap.h"

extern ILogger* gLogger;

#endif
