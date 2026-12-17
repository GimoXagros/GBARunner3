#!/usr/bin/env python3
"""Boot the packed BlockDS ARM7 up to service-ready IPC in DS and DSi modes.

Requires pyelftools and Unicorn. ARM9 IPC and device responses are synthetic. This exercises
the real ARM7 CRT, relocation, C++ initialization, IRQ setup and libtwl handoff,
without predicting physical timing, storage I/O or audible output.
"""
import argparse
import hashlib
import json
import struct
from pathlib import Path

from elftools.elf.elffile import ELFFile
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM, UC_HOOK_CODE, UC_HOOK_MEM_READ, UC_HOOK_MEM_WRITE
from unicorn.arm_const import (
    UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3,
)

SYNC = 0x04000180


def boot(nds, symbols, sections, dsi):
    offset, entry, load, size = struct.unpack_from("<4I", nds, 0x30)
    twl_offset, _, twl_load, twl_size = struct.unpack_from("<4I", nds, 0x1D0)
    assert entry == symbols["_start"] == load
    assert offset + size <= len(nds) and twl_offset + twl_size <= len(nds)
    assert symbols["_dldi_start"] == 0x03800000
    assert symbols["__end__"] <= symbols["__sp_usr"] == 0x0380FD00
    assert symbols["__arm7i_start__"] == 0x03000000
    cpu = Uc(UC_ARCH_ARM, UC_MODE_ARM)
    cpu.mem_map(0x02000000, 0x1000000)
    cpu.mem_map(0x03800000, 0x10000)
    cpu.mem_map(0x04000000, 0x2000)
    cpu.mem_write(0x03800000, b"\xA5" * 0x10000)
    cpu.mem_write(load, nds[offset:offset + size])
    if dsi:
        cpu.mem_map(0x03000000, 0x40000)
        cpu.mem_write(0x03000000, b"\xA5" * 0x40000)
        cpu.mem_write(twl_load, nds[twl_offset:twl_offset + twl_size])
        cpu.mem_write(0x02FFE000, nds[:0x1000])

    # The paired ARM9 CRT answers 9/B/D with A/C/mode. After 7/7, the
    # bootstrap echoes ARM7's 0 before libtwl exchanges A/B/C.
    trace = []
    replies = (0, 10, 12, int(dsi), 7, 0, 10, 11, 12)

    def write_sync(machine, access, addr, size, value, user):
        trace.append((value >> 8) & 15)
        if len(trace) == 9:
            machine.emu_stop()

    def read_sync(machine, access, addr, size, value, user):
        machine.mem_write(addr, bytes([replies[len(trace)]]))

    cpu.hook_add(UC_HOOK_MEM_WRITE, write_sync, begin=SYNC, end=SYNC + 3)
    cpu.hook_add(UC_HOOK_MEM_READ, read_sync, begin=SYNC, end=SYNC + 3)
    cpu.emu_start(entry, symbols["dmaSetParams"], count=100000)
    assert trace == [9, 11, 13, 7, 0, 10, 11, 12], trace
    assert cpu.reg_read(UC_ARM_REG_PC) == symbols["dmaSetParams"]
    assert cpu.mem_read(symbols["__dsimode"], 1) == bytes([dsi])
    assert cpu.mem_read(0x0380FFFC, 4) == struct.pack("<I", symbols["rtos_irqVector"])
    assert cpu.reg_read(UC_ARM_REG_R0) == 3
    assert cpu.mem_read(cpu.reg_read(UC_ARM_REG_R1), 4) == bytes(4)
    assert cpu.reg_read(UC_ARM_REG_R2) == 0x04000400
    assert cpu.reg_read(UC_ARM_REG_R3) == 0x85000040
    for name, base, data in sections:
        if name == ".twl" and not dsi:
            continue
        assert cpu.mem_read(base, len(data)) == data, name

    # Let the first sound DMA complete and provide a VCOUNT value past
    # the framerate-adjustment setup wait. Skip actual firmware and SD I/O.
    cpu.mem_write(0x04000006, struct.pack("<H", 212))

    def finish_dma(machine, access, addr, size, value, user):
        machine.mem_write(0x040000DC, bytes(4))

    def skip_device(machine, address, size, user):
        machine.reg_write(UC_ARM_REG_R0, 0)
        machine.reg_write(UC_ARM_REG_PC, machine.reg_read(UC_ARM_REG_LR))

    cpu.hook_add(UC_HOOK_MEM_READ, finish_dma, begin=0x040000DC, end=0x040000DF)
    for target in ("readUserSettings", "TMIO_init", "SDMMC_init"):
        pc = symbols[target] & ~1
        cpu.hook_add(UC_HOOK_CODE, skip_device, begin=pc, end=pc)
    cpu.emu_start(symbols["dmaSetParams"], 0, count=250000)
    assert trace[-1] == 7, trace
    assert cpu.mem_read(0x04000108, 4) == struct.pack("<HH", 0, 0xC3)  # RTC timer 2
    assert cpu.mem_read(0x04000210, 4) == struct.pack("<I", 0x40025)  # FIFO, timer 2, VCount, VBlank
    assert bool(cpu.mem_read(0x04000218, 1)[0] & 0x40) == dsi  # MCU IRQ
    return {"mode": "DSi" if dsi else "DS", "arm7_sync_writes": trace}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("arm7", type=Path)
    parser.add_argument("nds", type=Path)
    args = parser.parse_args()
    with args.arm7.open("rb") as stream:
        elf = ELFFile(stream)
        symbols = {s.name: s["st_value"] for s in elf.get_section_by_name(".symtab").iter_symbols()}
        sections = [(s.name, s["sh_addr"], s.data()) for s in elf.iter_sections()
                    if s["sh_flags"] & 2 and s["sh_type"] != "SHT_NOBITS" and s["sh_size"]]
    nds = args.nds.read_bytes()
    print(json.dumps({
        "nds_sha256": hashlib.sha256(nds).hexdigest(),
        "results": [boot(nds, symbols, sections, mode) for mode in (False, True)],
        "hardware_timing_tested": False,
    }, indent=2))


if __name__ == "__main__":
    main()
