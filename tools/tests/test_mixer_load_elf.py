"""Run the ARM signed byte load in abort mode against synthetic ROM pages."""
from pathlib import Path
import sys
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM
from unicorn.arm_const import UC_ARM_REG_CPSR, UC_ARM_REG_SPSR, UC_ARM_REG_LR, UC_ARM_REG_SP, UC_ARM_REG_PC
from test_hicode_dispatch_elf import load_elf, REGS


def verify(symbols, sections, target, byte=None, instruction=0x51F3C0D1):
    cpu = Uc(UC_ARCH_ARM, UC_MODE_ARM)
    for addr, size in [(0, 0x8000), (0x02000000, 0x400000), (0x03000000, 0x8000),
                       (0x06800000, 0x100000), (0xffff8000, 0x8000)]:
        cpu.mem_map(addr, size)
    for addr, data in sections:
        cpu.mem_write(addr, data)

    def put(addr, value):
        cpu.mem_write(addr, value.to_bytes(4, "little"))

    pc = 0x03006230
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
    cpu.emu_start(symbols["memu_armDispatch"], end, count=100)
    assert cpu.reg_read(UC_ARM_REG_PC) == end
    if end == symbols["armDispatchContinue"]:
        assert cpu.reg_read(REGS[3]) == target - 1 and cpu.reg_read(UC_ARM_REG_LR) == instruction
    elif byte is None:
        assert cpu.reg_read(REGS[3]) == target and cpu.reg_read(REGS[8]) == target
    else:
        assert cpu.reg_read(UC_ARM_REG_CPSR) == 0x60000010
        expected = [0x11220000 + i for i in range(15)]
        expected[3] = target
        expected[12] = byte if byte < 128 else 0xffffff00 | byte
        assert [cpu.reg_read(reg) for reg in REGS[:15]] == expected


if __name__ == "__main__":
    syms, sections = load_elf(Path(sys.argv[1]))
    for opcode in (0x51F3C0D1, 0xE1F3C0D1):
        for addr in (0x08000000, 0x08000fff, 0x08201000, 0x09ffffff):
            for byte in (0, 127, 128, 255, None):
                verify(syms, sections, addr, byte, opcode)
    for addr in (0x02000000, 0x07ffffff, 0x0a000000):
        verify(syms, sections, addr)
    verify(syms, sections, 0x08000001, instruction=0x51F3C0D2)
    print("44 signed ROM load, writeback, boundary, miss and fallback checks passed")
