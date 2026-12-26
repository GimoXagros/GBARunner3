"""Schedule an ARM9 refill between two ARM7 loads in the linked Direct Sound code."""
import argparse
from pathlib import Path
import struct

from unicorn import UC_HOOK_CODE, UC_HOOK_MEM_READ, UC_HOOK_MEM_WRITE
from unicorn.arm_const import UC_ARM_REG_CPSR, UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_SP
from test_hicode_dispatch_elf import load_elf, REGS
from test_rtc_clock_elf import arm7_machine
from test_rtc_loader_elf import find_symbol

CHANNEL, PLAYER, RETURN = 0x02010000, 0x02010100, 0x02010200
WRITE, REQUEST, IPC = CHANNEL + 34, CHANNEL + 36, 0x04000180


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("elf", type=Path)
    symbols, sections = load_elf(parser.parse_args().elf)
    entry = find_symbol(symbols, "updateDirectChannel")

    def check(queued, pending, complete=False):
        cpu = arm7_machine(symbols, sections)
        read = 6
        write = (read + queued) & 7
        cpu.mem_write(CHANNEL, struct.pack("<8IHHB", *range(8), read, write, pending))
        cpu.mem_write(IPC, struct.pack("<I", 0x4100))
        interrupts = []
        cpu.hook_add(UC_HOOK_MEM_WRITE, lambda uc, op, a, n, v, data: interrupts.append(v),
                     begin=IPC, end=IPC)

        if complete:
            # Publish four words and acknowledge only after the old offset was latched.
            def observe(uc, op, addr, size, value, data):
                nonlocal observed
                observed = True

            def refill(uc, pc, size, data):
                nonlocal completed
                if observed and not completed:
                    for i in range(4):
                        uc.mem_write(CHANNEL + 4 * ((write + i) & 7), struct.pack("<I", 100 + i))
                    uc.mem_write(WRITE, struct.pack("<H", (write + 4) & 7))
                    uc.mem_write(REQUEST, b"\0")
                    completed = True

            observed = completed = False
            cpu.hook_add(UC_HOOK_MEM_READ, observe, begin=WRITE, end=WRITE)
            cpu.hook_add(UC_HOOK_CODE, refill)

        cpu.reg_write(UC_ARM_REG_CPSR, 0xd3)
        cpu.reg_write(UC_ARM_REG_SP, 0x0380f000)
        cpu.reg_write(UC_ARM_REG_LR, RETURN)
        for reg, value in zip(REGS, (CHANNEL, PLAYER, 1)):
            cpu.reg_write(reg, value)
        cpu.emu_start(entry, RETURN, count=200)
        assert cpu.reg_read(UC_ARM_REG_PC) == RETURN
        assert not complete or completed
        assert cpu.reg_read(REGS[0]) == read
        assert struct.unpack("<II", cpu.mem_read(PLAYER, 8)) == (3, read)
        r, w, request = struct.unpack("<HHB", cpu.mem_read(CHANNEL + 32, 5))
        assert (r, w) == (read + 1, (write + 4 * complete) & 7)
        need = queued < 4 and not pending
        assert interrupts == ([0x6100] if need else []), (queued, pending, complete, interrupts)
        assert request == (need or (pending and not complete))

    check(3, False)
    check(4, False)
    check(7, False)
    check(1, True)
    check(1, True, complete=True)
    print("PASS: linked ARM7 Direct Sound threshold, pending request and interleaved ARM9 refill")


if __name__ == "__main__":
    main()
