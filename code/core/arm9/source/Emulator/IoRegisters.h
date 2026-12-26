#pragma once

#ifdef GBAR3_BLOCKDS
// The shadow in IoRegisters.s is word aligned. Preserve halfword stores.
__attribute__((aligned(4)))
#endif
extern u8 emu_ioRegisters[0x20C];
