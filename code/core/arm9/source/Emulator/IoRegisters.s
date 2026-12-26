.section ".dtcm", "aw"

.global emu_ioRegisters
#ifdef GBAR3_BLOCKDS
.balign 4
#endif
emu_ioRegisters:
    .space 0x20C
