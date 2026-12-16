"""Exercise linked sound DMA with synthetic pointers, without any game data."""
import argparse
from pathlib import Path

from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM
from unicorn.arm_const import UC_ARM_REG_CPSR, UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_SP
from test_hicode_dispatch_elf import load_elf, REGS


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("elf", type=Path)
    symbols, sections = load_elf(parser.parse_args().elf)
    cpu = Uc(UC_ARCH_ARM, UC_MODE_ARM)
    for addr, size in [(0, 0x8000), (0x02000000, 0x400000), (0x03000000, 0x8000),
                       (0x06800000, 0x100000), (0xffff8000, 0x8000)]:
        cpu.mem_map(addr, size)
    for addr, data in sections:
        cpu.mem_write(addr, data)
    cpu.reg_write(UC_ARM_REG_CPSR, 0xd3)

    def put(addr, value, size=4):
        cpu.mem_write(addr, value.to_bytes(size, "little"))

    def call(name, *args, until=0x02010000):
        for reg, value in zip(REGS, args):
            cpu.reg_write(reg, value)
        cpu.reg_write(UC_ARM_REG_SP, 0x03007000)
        cpu.reg_write(UC_ARM_REG_LR, 0x02010000)
        cpu.emu_start(symbols[name], until, count=300)
        assert cpu.reg_read(UC_ARM_REG_PC) == until

    for channel in (1, 2):
        base = 0x0203e650 + (channel - 1) * 0x630
        fifo = 0x040000a0 + (channel - 1) * 4
        io = symbols["emu_ioRegisters"] + 0xb0 + 12 * channel
        cur = symbols["dma_state"] + 4 + 8 * channel
        request = symbols["gGbaSoundShared"] + 4 + (channel - 1) * 40 + 36

        def start(enabled=1, src=base, dst=fifo, control=0xb600, magic=0x68736d53,
                  slots=3, length=448, info=0x0203e300):
            put(symbols["dma_mp2kHighRing"], enabled)
            put(0x03007ff0, info)
            put(0x0203e300, magic)
            put(0x0203e30b, slots, 1)
            put(0x0203e310, length)
            put(io, src)
            put(io + 4, dst)
            call("dmaStartSound", channel, io, control)
            return int.from_bytes(cpu.mem_read(cur, 4), "little")

        for mismatch in (dict(enabled=0), dict(info=0), dict(magic=0), dict(src=base+16),
                         dict(dst=fifo+4), dict(control=0xb680), dict(slots=7, length=224),
                         dict(slots=11, length=144), dict(slots=4), dict(length=224)):
            assert start() == base + 896
            assert start(**mismatch) == mismatch.get("src", base)

        assert start(magic=0x68736d54) == base + 896
        call("dma_dmaSound", channel)  # No request, no advance.
        for i in range(180):
            expected = base + (896 + i * 16) % 1344
            if i in (91, 168):  # Seven bursts late, then a punctual restart.
                assert start() == expected
            put(request, 1, 1)
            call("dma_dmaSound", channel, until=symbols["dma_immTransferSafe32"])
            assert [cpu.reg_read(r) for r in REGS[:4]] == [expected, fifo, 16, 1]
    print("Both channels passed ring wrap, restart jitter, inactive request and fallback checks")


if __name__ == "__main__":
    main()
