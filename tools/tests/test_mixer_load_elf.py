"""Run the ARM signed byte load in abort mode against synthetic ROM pages."""
from pathlib import Path
import sys
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM, UC_HOOK_CODE
from unicorn.arm_const import UC_ARM_REG_CPSR, UC_ARM_REG_SPSR, UC_ARM_REG_LR, UC_ARM_REG_SP, UC_ARM_REG_PC
from test_hicode_dispatch_elf import load_elf, REGS


def verify(symbols, sections, target, byte=None, instruction=0x51F3C0D1, *,
           pc=0x03006254, cursor=None, copied=0, corrupt=None):
    cpu = Uc(UC_ARCH_ARM, UC_MODE_ARM)
    for addr, size in [(0, 0x8000), (0x02000000, 0x400000), (0x03000000, 0x8000),
                       (0x06800000, 0x100000), (0xffff8000, 0x8000)]:
        cpu.mem_map(addr, size)
    for addr, data in sections:
        cpu.mem_write(addr, data)

    def put(addr, value):
        cpu.mem_write(addr, value.to_bytes(4, "little"))

    if cursor is not None:
        scratch = symbols["memu_mixerScratch"]
        assert scratch % 32 == 0
        canary = bytes([0xa5]) * (1536 + 8)
        cpu.mem_write(scratch - 4, canary)
        put(0x0203e300, 0x68736d54)
        put(0x0203e310, 448)
        put(0x0300634c, 0xe28fc004)
        put(0x03006350, 0xe89c200c)
        put(0x03006358, 0x11220002)
        put(0x0300635c, cursor)
        put(0x03006360, 0x1122000d)
        if corrupt:
            put(corrupt, 0)
        cpu.mem_write(0x02100000, bytes(range(256)) * 16)
    cpu.reg_write(UC_ARM_REG_CPSR, 0xd3)
    cpu.reg_write(UC_ARM_REG_LR, pc)
    cpu.emu_start(symbols["memu_enableMixerFetch"], pc, count=12)
    assert cpu.reg_read(UC_ARM_REG_PC) == pc
    put(pc, instruction)
    table = symbols["sdc_romBlockToCacheBlock"] - (0x08000000 >> 10)
    put(symbols["memu_adjustedRomBlockToCacheBlockAddress"], table)
    cpu.reg_write(UC_ARM_REG_CPSR, 0xd1)
    cpu.reg_write(UC_ARM_REG_SP, 0x03007e00)
    cpu.reg_write(UC_ARM_REG_CPSR, 0x10)
    for i, reg in enumerate(REGS[:15]):
        cpu.reg_write(reg, 0x11220000 + i)
    cpu.reg_write(REGS[3], target - 1)
    cpu.reg_write(UC_ARM_REG_CPSR, 0xd7)
    cpu.reg_write(UC_ARM_REG_SPSR, 0x60000010)
    cpu.reg_write(UC_ARM_REG_LR, pc + 8)
    if byte is not None:
        put(table + (target >> 12) * 4, 0x02100000)
        cpu.mem_write(0x02100000 + (target & 4095), bytes([byte]))
        end = pc + 4
    elif 0x08000000 <= target < 0x0a000000 and instruction in (0x51F3C0D1, 0xE1F3C0D1):
        end = symbols["memu_load8RomCacheMiss"]
    else:
        end = symbols["armDispatchContinue"]
    steps = []
    cpu.hook_add(UC_HOOK_CODE, lambda uc, addr, size, user: steps.append(addr))
    cpu.emu_start(symbols["memu_armDispatch"], end, count=1700)
    assert cpu.reg_read(UC_ARM_REG_PC) == end
    if end == symbols["armDispatchContinue"]:
        assert cpu.reg_read(REGS[8]) == int.from_bytes(cpu.mem_read(symbols["memu_arm_table_addr"], 4), "little")
        assert cpu.reg_read(REGS[3]) == target - 1 and cpu.reg_read(UC_ARM_REG_LR) == instruction
        return
    if byte is None:
        assert cpu.reg_read(UC_ARM_REG_LR) == symbols["memu_armLdrsbR12"]
        assert cpu.reg_read(REGS[9]) == (target & 4095) << 20
        assert cpu.reg_read(REGS[12]) == target & ~0xC00
        assert cpu.reg_read(REGS[3]) == target and cpu.reg_read(REGS[8]) == target
        # Run the linked miss and return sequence. Supply only the page
        # returned by the storage call, without touching a real save/ROM.
        cpu.emu_start(end, symbols["sdc_loadRomBlockDirect"], count=8)
        assert cpu.reg_read(UC_ARM_REG_PC) == symbols["sdc_loadRomBlockDirect"]
        assert cpu.reg_read(REGS[0]) == target & ~0xC00
        byte = 0x81
        cpu.mem_write(0x02101000 + (target & 4095), bytes([byte]))
        cpu.reg_write(REGS[0], 0x02101000)
        cpu.emu_start(cpu.reg_read(UC_ARM_REG_LR), pc + 4, count=32)
    elif "__bothinit_array_start" in symbols and pc == 0x03006254:
        limit = 33 if "memu_mixerScratch" in symbols else 30
        assert len(steps) <= limit, len(steps)

    def check_return(value, source=0x02100000):
        assert cpu.reg_read(UC_ARM_REG_PC) == pc + 4
        assert cpu.reg_read(UC_ARM_REG_CPSR) == 0x60000010
        expected = [0x11220000 + i for i in range(15)]
        expected[3] = scratch + (target & 3) if copied else target
        if cursor is not None:
            data = cpu.mem_read(source + (target & 0xffc), copied) if copied else b""
            assert cpu.mem_read(scratch - 4, len(canary)) == canary[:4] + data + canary[4 + copied:]
        expected[12] = value if value < 128 else 0xffffff00 | value
        assert [cpu.reg_read(reg) for reg in REGS[:15]] == expected

    check_return(byte)
    if cursor is not None and end == symbols["memu_load8RomCacheMiss"]:
        return  # No span was staged on a miss.
    # Replace the mapping at the same guest address between two accesses.
    put(table + (target >> 12) * 4, 0x02102000)
    cpu.mem_write(0x02102000 + (target & 4095), bytes([byte ^ 255]))
    cpu.reg_write(REGS[3], target - 1)
    cpu.reg_write(UC_ARM_REG_CPSR, 0xd7)
    cpu.reg_write(UC_ARM_REG_SPSR, 0x60000010)
    cpu.reg_write(UC_ARM_REG_LR, pc + 8)
    cpu.emu_start(symbols["memu_armDispatch"], pc + 4, count=1700)
    check_return(byte ^ 255, 0x02102000)
    if copied:
        # Run the two guest restore instructions at loop exit.
        cpu.emu_start(0x0300634c, 0x03006354, count=2)
        assert cpu.reg_read(UC_ARM_REG_PC) == 0x03006354
        assert cpu.reg_read(REGS[3]) == cursor
        assert cpu.reg_read(REGS[2]) == 0x11220002 and cpu.reg_read(UC_ARM_REG_SP) == 0x1122000d


if __name__ == "__main__":
    syms, sections = load_elf(Path(sys.argv[1]))
    for opcode in (0x51F3C0D1, 0xE1F3C0D1):
        for addr in (0x08000000, 0x08000fff, 0x08201000, 0x09ffffff):
            for byte in (0, 127, 128, 255, None):
                verify(syms, sections, addr, byte, opcode)
    for addr in (0x02000000, 0x07ffffff, 0x0a000000):
        verify(syms, sections, addr)
    verify(syms, sections, 0x08000001, instruction=0x51F3C0D2)
    for opcode in (0xE1F3C0D2, 0xE1F3B0D1, 0x11F3C0D1):
        verify(syms, sections, 0x08000fff, instruction=opcode)
    if "memu_mixerScratch" in syms:
        base = 0x08000000

        def stage(start, end, size=0, **kwargs):
            verify(syms, sections, base + start, 0x81, pc=0x03006230,
                   cursor=base + end, copied=size, **kwargs)

        for offset in range(4):
            stage(offset, 1535, 1536)
        stage(4095, 4095, 4, instruction=0xe1f3c0d1)
        stage(5, 10, 8)
        stage(3, 1536)
        stage(8, 3)
        stage(3, 2)
        stage(4095, 4096)
        for guard in (0x0203e300, 0x0203e310, 0x0300634c, 0x03006350):
            stage(1, 31, corrupt=guard)
        verify(syms, sections, base + 1, 0x81, cursor=base + 31)
        verify(syms, sections, base + 1, pc=0x03006230, cursor=base + 31)
        print("Staged mixer bounds, guards, remapping and cursor restore passed")
    print("47 signed ROM load, writeback, boundary, miss and fallback checks passed")
