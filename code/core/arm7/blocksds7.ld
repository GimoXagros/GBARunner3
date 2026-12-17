/* Supplement the BlockDS ARM7 linker script. The ARM9 core reclaims all
 * shared WRAM, while the bootstrap relocates DLDI to private ARM7 WRAM. */
__shared_wram_size = 0;
__iwram_reserved_size = 0x100;
ASSERT(_dldi_start == 0x03800000, "ARM7 DLDI relocation address changed")
ASSERT(__end__ <= __sp_usr, "ARM7 data overlaps stacks")
