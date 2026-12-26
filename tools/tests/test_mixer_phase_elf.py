"""Exercise the linked mixer slot and publication SWIs with synthetic counters."""
from pathlib import Path
import struct
import sys

from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM
from unicorn.arm_const import UC_ARM_REG_CPSR, UC_ARM_REG_SPSR
from test_hicode_dispatch_elf import load_elf, REGS


INFO = 0x0203e300
PUBLISH_RETURN = 0x02200780
SLOT_RETURN = 0x023dc074


def machine(sections):
    cpu = Uc(UC_ARCH_ARM, UC_MODE_ARM)
    for addr, size in [(0, 0x8000), (0x02000000, 0x400000), (0x03000000, 0x8000),
                       (0x06800000, 0x100000), (0xffff8000, 0x8000)]:
        cpu.mem_map(addr, size)
    for addr, data in sections:
        cpu.mem_write(addr, data)

    return cpu


def expand(cpu, symbols):
    cpu.reg_write(REGS[0], 0x02010000)
    cpu.reg_write(REGS[13], 0x02030000)
    cpu.reg_write(REGS[14], 0x03007800)
    cpu.emu_start(symbols["patch_buildMixerLoops"], 0x03007800, count=20000)
    assert cpu.reg_read(REGS[15]) == 0x03007800


def verify(symbols, sections):
    assert {"patch_mixerPublish", "patch_mixerSlot", "dma_mixerSlots"} <= symbols.keys()
    cpu = machine(sections)
    # Exercise the actual loop builder with distinct synthetic instructions.
    # The game overwrites six words per lane and preserves the accumulator.
    start = 0x023b8000
    stride = 0x140
    code = struct.pack("<169I", *range(169))
    cpu.mem_write(0x02010000, code)
    expand(cpu, symbols)
    for variant in range(3):
        target = start + 64 + variant * stride
        cpu.reg_write(REGS[0], 0x0300636c + 24 * variant)
        cpu.reg_write(REGS[3], 0x03007910)
        cpu.emu_start(start, target, count=10)
        assert cpu.reg_read(REGS[15]) == target
        ops = 0x25c + 24 * variant
        expected = bytearray(code[0x100:0x23c])
        for group in (0x0c, 0xa4):
            for i in range(4):
                lane = group + i * 36
                expected[lane:lane+8] = code[ops:ops+8]
                expected[lane+12:lane+28] = code[ops+8:ops+24]
        assert cpu.mem_read(target, stride - 4) == expected
        cpu.emu_start(target + stride - 4, 0x0300634c, count=1)
        assert cpu.reg_read(REGS[15]) == 0x0300634c
    cpu.mem_write(0x03006368, struct.pack("<I", 0x12345678))
    cpu.reg_write(REGS[3], 0x08801234)
    cpu.emu_start(start, 0x030061d0, count=10)
    assert cpu.reg_read(REGS[15]) == 0x030061d0
    assert cpu.reg_read(REGS[2]) == 0x12345678

    def call(hook, ret, raw, *, base=INFO, magic=0x68736d54, slots=3, samples=448):
        state = bytearray([0xa5] * 32)
        struct.pack_into("<IB6xB4xI", state, 0, magic, raw, slots, samples)
        cpu.mem_write(base, bytes(state))
        flags = (0x98000000 if raw & 1 else 0x60000000) | 0x30
        cpu.reg_write(UC_ARM_REG_CPSR, flags)
        guest = [0x11220000 + i for i in range(15)]
        if hook == "patch_mixerSlot":
            guest[0] = base
        for reg, value in zip(REGS, guest):
            cpu.reg_write(reg, value)
        cpu.reg_write(UC_ARM_REG_CPSR, 0xd3)
        cpu.reg_write(UC_ARM_REG_SPSR, flags)
        cpu.reg_write(REGS[13], 0xa0)
        cpu.reg_write(REGS[14], ret)
        cpu.emu_start(symbols[hook], ret, count=64)
        assert cpu.reg_read(REGS[15]) == ret
        assert cpu.reg_read(UC_ARM_REG_CPSR) == flags
        if ret == PUBLISH_RETURN:
            guest[0] = cpu.reg_read(REGS[0])  # Overwritten by the next instruction.
            guest[1] = 0x03003578  # Original VBlank literal load.
        elif ret == SLOT_RETURN:
            guest[4] = cpu.reg_read(REGS[4])  # Checked by the caller.
            guest[7] = cpu.reg_read(REGS[7])  # Overwritten by the next instruction.
        assert [cpu.reg_read(reg) for reg in REGS[:15]] == guest, hook
        assert cpu.mem_read(base, len(state)) == state
        return cpu.reg_read(REGS[4])

    def publish():
        call("patch_mixerPublish", PUBLISH_RETURN, 3, magic=0x68736d53)

    def select(raw, **kwargs):
        return call("patch_mixerSlot", SLOT_RETURN, raw, **kwargs)

    slots = symbols["dma_mixerSlots"]

    def ring():
        return struct.unpack("<4I", cpu.mem_read(slots, 16))

    # VBlank without a mix cannot make stale samples readable.
    publish()
    assert ring() == (0, 0, 0, 0)
    ready = [0, 0, 0]
    for i, raw in enumerate((3, 2, 3, 3, 2, 1)):
        index = i % 3 + 1
        expected = (1, 3, 2)[index - 1]  # Guest countdown for offsets 0, 448, 896.
        ready[index - 1] = 0
        assert select(raw) == expected
        assert ring() == (index, *ready)
        call("patch_mixerPublish", 0x02200824, 2)
        call("patch_mixerSlot", 0x023dc184, 3)
        assert ring() == (index, *ready)
        assert select(1) == expected  # No publication since first selection.
        assert ring() == (index, *ready)
        publish()
        ready[index - 1] = 6
        assert ring() == (0x100 + index, *ready)
        # Model partial consumption. A second publication must not refill it.
        cpu.mem_write(slots + 4 * index, struct.pack("<I", 4))
        ready[index - 1] = 4
        publish()
        assert ring() == (0x100 + index, *ready)

    # A live guard failure invalidates pending and completed data.
    for raw, args in [(3, dict(base=INFO + 0x100)), (3, dict(magic=0x68736d53)),
                      (3, dict(slots=4)), (3, dict(samples=224)), (0, {}), (4, {}), (255, {})]:
        cpu.mem_write(slots, struct.pack("<4I", 2, 6, 0, 4))
        assert select(raw, **args) == raw, args
        publish()
        assert ring() == (0, 0, 0, 0), args


def compare_guest(elf, path):
    """Optional local test. Execute both versions on synthetic sample data."""
    from random import Random

    symbols, sections = load_elf(elf)
    with path.open("rb") as rom:
        rom.seek(0x80ddf0)
        code = rom.read(0x2a4)
    fingerprint = 2166136261
    for byte in code:
        fingerprint = ((fingerprint ^ byte) * 16777619) & 0xffffffff
    if len(code) != 0x2a4 or fingerprint != 0x20aa4bad:
        raise ValueError("Unknown mixer, expected Unbound v2.1.1.1")

    cpu = machine(sections)
    cpu.mem_write(0x02010000, code)
    expand(cpu, symbols)
    rng = Random(39)
    for case in range(180):
        variant = case % 3
        count = (8, 16, 224, 448)[case // 3 % 4]
        samples = rng.randbytes(1450)
        accum = rng.randbytes(count * 4)
        regs = [rng.getrandbits(32) for _ in range(15)]
        regs[0] = 0x0300636c + variant * 24
        regs[3] = 0x03007000
        regs[4] = (variant - 1) * (1 << 23) + rng.randrange(1 << 23)
        regs[5] = 0x03001000
        regs[6] = rng.randrange(-128, 128)
        regs[7] = rng.randrange(1 << 23)
        regs[8] = count
        regs[12] = rng.randrange(-255, 256)

        def mix(pc):
            cpu.mem_write(0x030060e0, struct.pack("<I", count))
            cpu.mem_write(0x03006110, code)
            cpu.mem_write(regs[3], samples)
            cpu.mem_write(regs[5], accum)
            cpu.reg_write(UC_ARM_REG_CPSR, 0x10)
            for reg, value in zip(REGS, regs):
                cpu.reg_write(reg, value)
            cpu.ctl_flush_tb()
            cpu.emu_start(pc, 0x0300634c, count=50000)
            assert cpu.reg_read(REGS[15]) == 0x0300634c
            return (cpu.mem_read(regs[5], len(accum)), [cpu.reg_read(r) for r in REGS],
                    cpu.reg_read(UC_ARM_REG_CPSR))

        assert mix(0x030061cc) == mix(0x023b8000), case
    print("180 guest loop comparisons passed, including accumulators, registers and flags")


if __name__ == "__main__":
    verify(*load_elf(Path(sys.argv[1])))
    for rom_path in sys.argv[2:]:
        compare_guest(Path(sys.argv[1]), Path(rom_path))
    print("Mixer slot order, one-shot publication, mode guards, registers and flags passed")
