"""Exercise the linked SoundMode SWI with a synthetic Thumb caller and sound state."""
import struct
import sys
from pathlib import Path

from unicorn import Uc, UC_ARCH_ARM, UC_HOOK_MEM_WRITE, UC_MODE_ARM
from unicorn.arm_const import UC_ARM_REG_CPSR, UC_ARM_REG_LR, UC_ARM_REG_SPSR
from test_hicode_dispatch_elf import REGS, load_elf

INFO, MAGIC = 0x0203E300, 0x68736D53
SITE, POP = 0x023DD64E, 0x023DD6C2


def main(elf):
    symbols, sections = load_elf(elf)
    assert "patch_soundModeByte" in symbols, "SoundMode hook missing from ARM9"
    cpu = Uc(UC_ARCH_ARM, UC_MODE_ARM)
    for addr, size in [(0, 0x8000), (0x02000000, 0x400000), (0x03000000, 0x8000),
                       (0x06800000, 0x100000), (0xFFFF8000, 0x8000)]:
        cpu.mem_map(addr, size)
    for addr, data in sections:
        cpu.mem_write(addr, data)
    cpu.mem_write(symbols["patch_swiTable"] + 4, struct.pack("<I", symbols["patch_soundModeByte"]))
    cpu.mem_write(POP, struct.pack("<H", 0xBC30))  # pop {r4, r5}
    stores = []
    cpu.hook_add(UC_HOOK_MEM_WRITE, lambda uc, op, a, n, v, data: stores.append((a, n, v)))

    def check(mode, fast=False, info=INFO, lock=MAGIC + 1, slots=3, samples=448, site=SITE):
        # The SWI replaces the lock store. A byte update must never publish
        # even a temporary busy value that could suppress a VBlank mix.
        state = bytearray([0x5A] * 24)
        struct.pack_into("<I", state, 0, MAGIC)
        state[11] = slots
        struct.pack_into("<I", state, 16, samples)
        cpu.mem_write(info, bytes(state))
        regs = [0x11220000 + i for i in range(16)]
        regs[0], regs[1], regs[3], regs[5], regs[13] = lock, MAGIC, mode, info, 0x03007B00
        cpu.mem_write(regs[13], struct.pack("<II", 0x44556677, 0x88776655))
        flags = 0x98000030  # Thumb user mode, Q set, NZCV distinct from the fast exit.
        cpu.reg_write(UC_ARM_REG_CPSR, flags)
        for reg, value in zip(REGS[:15], regs):
            cpu.reg_write(reg, value)
        cpu.reg_write(UC_ARM_REG_CPSR, 0xD3)
        cpu.reg_write(UC_ARM_REG_SPSR, flags)
        cpu.mem_write(site, struct.pack("<H", 0xDFA1))
        cpu.reg_write(UC_ARM_REG_LR, site + 2)
        stores.clear()
        if site != SITE:
            expected = []
            regs[15] = site + 2
        elif fast:
            expected = [(info + 5, 1, mode & 127)]
            regs[0], regs[4], regs[5] = MAGIC, 0x44556677, 0x88776655
            regs[13] += 8
            regs[15] = POP + 2
            flags = 0x68000030  # Final guest CMP against zero, Q preserved.
        else:
            expected = [(info, 4, lock)]
            regs[15] = SITE + 2
        cpu.emu_start(symbols["vm_swi"], regs[15], count=64)
        assert stores == expected, (mode, site, stores, expected)
        assert cpu.reg_read(UC_ARM_REG_CPSR) == flags, mode
        assert [cpu.reg_read(reg) for reg in REGS] == regs, mode

    for value in range(256):
        check(value, fast=value >= 128)
    for value in (0x100, 0x180, 0x94CC00, 0xFFFFFFFF):
        check(value)
    check(0x80, info=INFO + 0x40)
    check(0x80, lock=MAGIC)
    check(0x80, slots=6)
    check(0x80, samples=224)
    # The same SWI at another PC must perform neither the fast store nor the lock store.
    check(0x80, site=SITE - 0x1000)
    check(0x100, site=SITE - 0x1000)
    print("PASS: SoundMode byte updates, lock fallback, Thumb return and register preservation")


if __name__ == "__main__":
    main(Path(sys.argv[1]))
