"""Exercise a built BlocksDS ARM9 bootstrap up to the first hypervisor instruction.

Run after the BlocksDS build with its output directory as the only argument.
Requires pyelftools and unicorn. Models ARM7 IPC replies, DMA, and LCD readiness.
CP15/cache and CPU clock routines are skipped. This is not a hardware timing test.
"""

import argparse
import struct
from pathlib import Path

from elftools.elf.elffile import ELFFile
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM, UC_HOOK_MEM_READ, UC_HOOK_MEM_WRITE
from unicorn.arm_const import UC_ARM_REG_PC, UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R8


IPC_SYNC = 0x04000180
IPC_SEND = 0x04000188
DMA3_CR = 0x040000DC
ARGV = 0x02FFFE70
CORE = 0x06800000
DLDI = 0x03800000
EWRAM = 0x02040000


def check_twl_layout(elf, rom):
    # The DSi-only ARM7 segment runs in NWRAM-A. ARM9 separately owns NTR
    # shared WRAM at the same numerical address after the core takes over.
    assert rom[0x12] == 2
    assert rom[0x180:0x184] == bytes((0x81, 0x85, 0x89, 0x8D))
    assert struct.unpack_from("<I", rom, 0x194)[0] == 0  # ARM9 MBK6
    mbk6 = struct.unpack_from("<I", rom, 0x1A0)[0]
    first = 0x03000000 + ((mbk6 & 0xFF0) >> 4) * 65536
    limit = 0x03000000 + (mbk6 >> 20) * 65536
    assert (mbk6 >> 12) & 3 == 3 and limit - first == 256 * 1024
    code, bss = elf.get_section_by_name(".twl"), elf.get_section_by_name(".twl_bss")
    assert code["sh_addr"] == first <= bss["sh_addr"] < limit
    assert bss["sh_addr"] + bss["sh_size"] <= limit
    offset, _, source, length = struct.unpack_from("<4I", rom, 0x1D0)
    assert source == elf.get_section_by_name(".symtab").get_symbol_by_name("__arm7i_lma__")[0]["st_value"]
    assert rom[offset:offset + length] == code.data()


def check_boot(elf, rom, core, dsi, delay, argc):
    symbols = {s.name: s["st_value"] for s in elf.get_section_by_name(".symtab").iter_symbols()}
    assert "fifoInit" not in symbols
    end = max(symbols["__end__"], symbols["__twl_end__"])
    assert end + 4096 < EWRAM, "Not enough room for argv before core data"
    cpu = Uc(UC_ARCH_ARM, UC_MODE_ARM)
    cpu.mem_map(0x01000000, 0x8000)
    cpu.mem_map(0x02000000, 0x1000000)
    cpu.mem_map(0x04000000, 0x200000)
    cpu.mem_map(CORE, 0x40000)

    def write(addr, value):
        cpu.mem_write(addr, struct.pack("<I", value))

    def read(addr):
        return struct.unpack("<I", cpu.mem_read(addr, 4))[0]

    offset, start, base, size = struct.unpack_from("<IIII", rom, 0x20)
    assert start == symbols["_start"]
    cpu.mem_write(base, rom[offset:offset + size])
    assert rom.count(bytes.fromhex("EDA58DBF") + b" Chishm\0") == 1

    # Patch the emulator's RAM copy only. ITCM code relocates during startup.
    for name in ("__libnds_mpu_setup", "setCpuClock", "CP15_CleanAndFlushDCache",
                 "CP15_FlushDCache", "CP15_FlushICache", "CP15_CleanAndFlushDCacheRange"):
        address = symbols[name]
        segment = next(s for s in elf.iter_segments()
                       if s["p_vaddr"] <= address < s["p_vaddr"] + s["p_filesz"])
        cpu.mem_write(segment["p_paddr"] + address - segment["p_vaddr"], bytes.fromhex("1eff2fe1"))
    cpu.reg_write(UC_ARM_REG_R8, 0x03000000 if dsi else 0x02400000)

    replies = [0, 9, 11, 13, 7, 0, 10, 11, 12, 7]
    sync, transfers, commands = [], [], []
    remaining = 0

    def on_read(_cpu, _access, addr, _size, _data, _context):
        nonlocal remaining
        if addr == IPC_SYNC:
            if remaining:
                remaining -= 1
            else:
                write(addr, (read(addr) & 0xF00) | replies[len(sync)])
        elif addr == DMA3_CR:
            write(addr, read(addr) & 0x7FFFFFFF)
        elif addr == 0x04000004 and dsi:
            write(addr, 64)

    def on_write(_cpu, _access, addr, _size, data, _context):
        nonlocal remaining
        if addr == IPC_SYNC:
            sync.append((data >> 8) & 15)
            remaining = delay
        elif addr == IPC_SEND:
            command = (data >> 5) * 4
            assert data & 31 == 17 and read(command) == 0  # FS, DLDI_SETUP
            driver = read(command + 4)
            assert driver == symbols["_dldi_start"] and read(driver) == 0xBF8DA5ED
            assert read(driver + 0x40) == DLDI and read(driver + 0x44) == DLDI + 0x4000
            commands.append(driver)
        elif addr == DMA3_CR and data >> 31:
            length = (data & 0x1FFFFF) * (4 if data & 0x4000000 else 2)
            src, dst = read(addr - 8), read(addr - 4)
            transfers.append((src, dst, length))
            if dst == CORE and src == symbols["gbarunner9_bin"]:
                cpu.mem_write(dst, bytes(cpu.mem_read(src, length)))

    for kind, hook in ((UC_HOOK_MEM_READ, on_read), (UC_HOOK_MEM_WRITE, on_write)):
        cpu.hook_add(kind, hook, begin=0x04000000, end=0x04000400)

    write(0x04004000, int(dsi))
    write(0x04000204, 0x44)
    path = b"fat:/GBA/example game.gba\0"
    if argc:
        args = b"fat:/GBARunner3.nds\0" + path + b"\0"
        cpu.mem_write(ARGV, struct.pack("<III", 0x5F617267, 0x02310000, len(args)))
        cpu.mem_write(0x02310000, args)
    cpu.emu_start(start, CORE, count=100000)
    assert cpu.reg_read(UC_ARM_REG_PC) == CORE, (hex(cpu.reg_read(UC_ARM_REG_PC)), sync)
    argv = read(ARGV + 16)
    assert cpu.reg_read(UC_ARM_REG_R0) == argc and cpu.reg_read(UC_ARM_REG_R1) == argv
    if argc:
        assert end <= argv and argv + 8 < EWRAM
        assert bytes(cpu.mem_read(read(argv + 4), len(path))) == path
    assert read(0x04000208) == 0 and read(0x04000210) == 0
    assert read(0x04000304) & 0xFFFF == 0x8203
    assert sync == [0, 10, 12, int(dsi), 7, 0, 10, 11, 12]
    assert len(commands) == 1 and read(0x04000204) == 0x844
    assert [(dst, n) for _, dst, n in transfers[-3:-1]] == [(0x05000200, 32), (0x05000220, 32)]
    assert transfers[-1] == (symbols["gbarunner9_bin"], CORE, len(core))
    assert bytes(cpu.mem_read(CORE, len(core))) == core
    print(f"PASS ARM9 bootstrap dsi={dsi} delay={delay} argc={argc} core={len(core)}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path, help="BlocksDS output directory")
    build = parser.parse_args().build
    rom = (build / "GBARunner3.nds").read_bytes()
    core = (build / "core9" / "gbarunner9.bin").read_bytes()
    with (build / "core7" / "arm7.elf").open("rb") as stream:
        check_twl_layout(ELFFile(stream), rom)
    with (build / "bootstrap" / "boot.elf").open("rb") as stream:
        elf = ELFFile(stream)
        for case in ((False, 0, 0), (False, 95, 2), (True, 0, 2), (True, 97, 0)):
            check_boot(elf, rom, core, *case)


if __name__ == "__main__":
    main()
