#pragma once
#ifdef GBAR3_BLOCKDS
// BlockDS's umbrella header includes a second, incompatible TMIO/SDMMC API.
// Keep the project's drivers and libtwl's register definitions in charge.
#include <nds/dma.h>
#include <nds/system.h>
#undef REG_IME
#undef REG_IE
#undef REG_IF
#undef REG_VCOUNT
#undef REG_DISPSTAT
#else
#include <nds.h>
#endif
