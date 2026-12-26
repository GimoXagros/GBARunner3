#!/usr/bin/env python3
"""Run linked IRQ call sites. Callback bodies/MMIO timing are NOT emulated.

Checks actual linked SP, caller register preservation, stack boundary canary,
capture C/D alternation and hardware dispatch order. Does not prove hardware
latency, callback body stack high-water use, or absence of flicker.
"""
import argparse
import json
import struct
from pathlib import Path
from elftools.elf.elffile import ELFFile
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM, UC_HOOK_CODE
from unicorn.arm_const import UC_ARM_REG_CPSR, UC_ARM_REG_SPSR, UC_ARM_REG_SP, UC_ARM_REG_LR, UC_ARM_REG_PC
from test_hicode_dispatch_elf import load_elf, REGS


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("elf", type=Path)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    symbols, sections = load_elf(args.elf)
    results = []
    if "irq_emptyScanline" in symbols:
        # Several exception tables use the same local symbol names.
        # The IRQ table indexes the low nibble of CPSR with a 32-byte stride.
        with args.elf.open("rb") as stream:
            table = ELFFile(stream).get_section_by_name(".symtab")
            modes = {0: "usr", 1: "fiq", 2: "irq", 3: "svc", 7: "abt", 11: "und", 15: "sys"}
            for index, name in modes.items():
                addresses = [s["st_value"] for s in table.get_symbol_by_name("old_mode_" + name)]
                assert 0x18C + index * 32 in addresses, name
        assert symbols["irq_emptyScanline"] == 0x18C + 8 * 32
        results.append("Seven IRQ mode entries preserved around the empty callback handler")
    callbacks = {symbols[n]: n for n in [*(f"dma_dma{i}Transfer" for i in range(4)),
                                        "dma_dmaSound", "sav_writePendingFiles"]}

    def machine():
        uc = Uc(UC_ARCH_ARM, UC_MODE_ARM)
        for address, size in [(0, 0x8000), (0x02000000, 0x400000), (0x04000000, 0x2000),
                              (0x06800000, 0x100000), (0xFFFF8000, 0x8000)]:
            uc.mem_map(address, size)
        for address, data in sections:
            uc.mem_write(address, data)
        uc.reg_write(UC_ARM_REG_CPSR, 0xD2)
        uc.reg_write(UC_ARM_REG_SPSR, 0x6000001F)
        for i in range(13):
            uc.reg_write(REGS[i], 0x11220000 + i)
        uc.reg_write(UC_ARM_REG_SP, 0x02018000)
        uc.reg_write(UC_ARM_REG_LR, 0x02010004)
        uc.mem_write(0x04000006, struct.pack("<H", 32))
        uc.mem_write(symbols["flashBusStackBase"], struct.pack("<I", 0xDEAD57AC))
        return uc

    def run(entry, endpoint, expected, mutation=False, uc=None):
        uc = uc or machine()
        before = [uc.reg_read(r) for r in REGS[:13]]
        observed = []
        if mutation:
            # Deliberately add LR to both stack masks at this real linked site.
            start = symbols[entry]
            code = bytes(uc.mem_read(start, 120))
            for offset in range(0, len(code), 4):
                word, = struct.unpack_from("<I", code, offset)
                if word in (0xE92D100F, 0xE8BD100F):
                    uc.mem_write(start + offset, struct.pack("<I", word | 0x4000))
        reached = False

        def hook(cpu, pc, size, _):
            nonlocal reached
            if pc == symbols[endpoint]:
                reached = True
                cpu.emu_stop()
            elif pc in callbacks:
                sp = cpu.reg_read(UC_ARM_REG_SP)
                assert sp % 8 == 0, f"misaligned C callback: {callbacks[pc]} SP={sp:08x}"
                if callbacks[pc] == "sav_writePendingFiles":
                    assert symbols["flashBusStackBase"] + 4 <= sp < symbols["flashBusStackEnd"]
                    assert cpu.reg_read(UC_ARM_REG_CPSR) & 0x80
                else:
                    assert symbols["dtcmIrqStack"] + 4 <= sp < symbols["dtcmIrqStackEnd"]
                observed.append(callbacks[pc])
                # An ABI-conforming callback may clobber every caller-saved reg.
                for i in (0, 1, 2, 3, 12):
                    cpu.reg_write(REGS[i], 0xA5A50000 + i)
                cpu.reg_write(UC_ARM_REG_PC, cpu.reg_read(UC_ARM_REG_LR))

        handle = uc.hook_add(UC_HOOK_CODE, hook)
        try:
            uc.emu_start(symbols[entry], 0x02010000, count=300)
            assert reached, (entry, "did not reach IRQ return boundary")
            assert observed == expected, (entry, observed, expected)
            assert [uc.reg_read(r) for r in REGS[:13]] == before, entry
            assert bytes(uc.mem_read(symbols["dtcmIrqStack"], 4)) == struct.pack("<I", 0xDEAD57AC)
            assert bytes(uc.mem_read(symbols["flashBusStackBase"], 4)) == struct.pack("<I", 0xDEAD57AC)
        finally:
            uc.hook_del(handle)
        return uc

    channels = [f"dma_dma{i}Transfer" for i in range(4)]
    for entry, endpoint, expected in [
        ("emu_hblankIrq", "emu_hblankIrqReturn", channels),
        ("emu_arm7Irq", "emu_arm7IrqReturn", ["dma_dmaSound"] * 2),
        ("vblankDma", "emu_vblankIrqReturn", channels),
        ("writePendingFiles", "emu_vblankIrqReturn", ["sav_writePendingFiles"]),
    ]:
        run(entry, endpoint, expected)
        results.append(f"{entry}: {len(expected)} linked calls aligned, registers and canary preserved")
    try:
        run("emu_arm7Irq", "emu_arm7IrqReturn", ["dma_dmaSound"] * 2, mutation=True)
    except AssertionError as error:
        assert "misaligned C callback" in str(error), error
        results.append("negative control: six-register push detected as misaligned")
    else:
        raise AssertionError("negative control was not detected")

    # Run actual capture update twice; no hardware completion/latency is modeled.
    uc = machine()
    for expected_cap, expected_mapping in [(0x80360000, 0x8480), (0x80370000, 0x8084),
                                           (0x80360000, 0x8480)]:
        run("emu_vblankIrq", "emu_vblankIrqReturn", channels, uc=uc)
        assert struct.unpack("<I", uc.mem_read(0x04000064, 4))[0] == expected_cap
        assert struct.unpack("<H", uc.mem_read(0x04000242, 2))[0] == expected_mapping
    results.append("capture register instructions: C/D/C alternation")

    # The actual vm_irq branches dispatch all pending combinations in order.
    dispatch = [(2, "emu_hblankIrq", "emu_hblankIrqReturn"),
                (1 << 16, "emu_arm7Irq", "emu_arm7IrqReturn"),
                (1, "emu_vblankIrq", "emu_vblankIrqReturn")]
    for subset in range(8):
        uc = machine()
        pending = sum(bit for i, (bit, _, _) in enumerate(dispatch) if subset & (1 << i))
        uc.mem_write(0x04000214, struct.pack("<I", pending))
        uc.mem_write(symbols["vm_emulatedIfImeIe"], bytes(4))
        uc.mem_write(symbols["vm_hwIrqMask"], bytes(4))
        uc.mem_write(symbols["vm_cpsr"], struct.pack("<I", 0xD3))
        observed = []

        def dispatch_hook(cpu, pc, size, _):
            for bit, handler, target in dispatch:
                if pc == symbols[handler]:
                    observed.append(handler)
                    cpu.reg_write(UC_ARM_REG_PC, symbols[target])

        uc.hook_add(UC_HOOK_CODE, dispatch_hook)
        uc.emu_start(symbols["vm_irq"], 0x02010000, count=100)
        assert uc.reg_read(UC_ARM_REG_PC) == 0x02010000
        assert observed == [handler for bit, handler, _ in dispatch if pending & bit]
        assert uc.reg_read(REGS[4]) == 0x11220004
        assert uc.reg_read(UC_ARM_REG_CPSR) == 0x6000001F
    results.append("eight pending combinations: HBlank -> ARM7 -> VBlank; exception return and R4 restored")
    # Enter after hardware dispatch, with a pending guest HBlank. A rejected
    # shortcut must reach the normal guest vector with its IF still pending.
    def scanline(scene, line, reject=None, *, flags=2, enabled=3, empty=False, guest=0x1F):
        uc = machine()
        uc.mem_map(0x03000000, 0x8000)
        uc.mem_map(0x03FFF000, 0x1000)

        def put(address, value, size=4):
            uc.mem_write(address, value.to_bytes(size, "little"))

        def get(address, size=4):
            return int.from_bytes(uc.mem_read(address, size), "little")

        slot, callback, handler, vector, wrapper, scroll = (
            (0x030014C8, 0x081794A5, 0x03001934, 0x03001904, 0x080009DD, 0x12)
            if scene == "city" else (0x03003100, 0x080D2E6D, 0x03003580, 0x0300354C, 0x080007DD, 0x10))
        if scene == "lazarus_grass":
            slot, callback, handler, vector, wrapper = 0x030014C8, 0x080B5199, 0x03001934, 0x03001904, 0x080009DD
            if line < 160:
                put(0x0201E7E0 + line * 2, 0x1234, 2)
        if scene == "grass":
            slot, callback, handler, vector, wrapper = 0x030014C4, 0x080B4309, 0x03001930, 0x03001900, 0x080009DD
            if line < 160:
                put(0x0201CA74 + line * 2, 0x1234, 2)
        for offset in (0x10, 0x12, 0x14, 0x18, 0x1C):
            put(0x04000000 + offset, 91, 2)
            put(symbols["emu_ioRegisters"] + offset, 73, 2)
        if reject == "slot":
            slot = 0x030014CC  # Adjacent to both grass slots, never registered.
        put(symbols["irq_scanlineSlot"], 0 if reject == "unknown" else slot)
        if scene == "lazarus_grass":
            put(symbols["irq_scanlineCallback"], 0x081794A5)
            put(symbols["irq_scanlineAlternate"], 0 if reject == "unmatched_leaf" else callback)
        else:
            put(symbols["irq_scanlineCallback"], callback)
        put(slot, 0 if empty else callback + (2 if reject == "callback" else 0))
        put(vector, wrapper + (2 if reject == "wrapper" else 0))
        # The two addresses mirror the same IWRAM word on the console.
        live_handler = handler + (4 if reject == "handler" else 0)
        put(0x03007FFC, live_handler)
        put(0x03FFFFFC, live_handler)
        put(0x04000006, line, 2)
        put(0x0201AC58, 16 if reject == "state" else 3, 1)
        put(0x03003BC0 + 3 * 40 + 12, 17, 2)
        put(0x02039A2C, 0x0203FFE6 if reject == "state" else 0x02012000)
        put(0x02012018, 23, 2)
        put(0x0201201A, 41, 2)
        put(0x03007FF8, 8, 2)
        put(slot + 12, 4, 2)
        pending = (enabled << 17) | 0x8000 | flags
        active = enabled & flags
        handled = not reject and active in (2, 3)
        dispatch = not handled or active != 2
        put(symbols["vm_emulatedIfImeIe"], pending)
        put(symbols["vm_cpsr"], guest)
        put(symbols["vm_regs_irq"], 0x03007E00)
        put(symbols["vm_irqSavedLR"], 0x02010004)
        put(symbols["vm_irqSavedR4"], 0x11220004)
        end = symbols["vm_jumpToIrqHandler"] if dispatch else 0x02010000
        if empty and "irq_emptyScanline" in symbols:
            def unexpected_callback(*args):
                raise AssertionError("empty HBlank took the C++ path")
            addr = symbols["irq_tryScanline"]
            uc.hook_add(UC_HOOK_CODE, unexpected_callback, begin=addr, end=addr)
        uc.emu_start(symbols["emu_vblankIrqReturn"], end, count=350)
        assert uc.reg_read(UC_ARM_REG_PC) == end
        assert get(symbols["vm_emulatedIfImeIe"]) == (pending & ~2 if handled else pending)
        assert get(0x03007FF8, 2) == (10 if handled else 8)
        assert get(slot + 12, 2) == (6 if handled else 4)
        value = (495 if 80 <= line <= 192 else 17) if scene == "city" else (23 if line < 80 else 41)
        writes = {scroll: value}
        if scene in ("grass", "lazarus_grass"):
            writes = {i: 0x1234 for i in (0x14, 0x18, 0x1C)} if line < 160 else {}
        if empty or not handled:
            writes = {}
        for offset in (0x10, 0x12, 0x14, 0x18, 0x1C):
            assert get(0x04000000 + offset, 2) == writes.get(offset, 91)
            assert get(symbols["emu_ioRegisters"] + offset, 2) == writes.get(offset, 73)
        if dispatch:
            assert uc.reg_read(REGS[4]) == live_handler
            frame = [get(0x03007E00 - 24 + 4 * i) for i in range(6)]
            assert frame == [0x11220000 + i for i in (0, 1, 2, 3, 12)] + [0x02010004]
            assert get(symbols["vm_spsr_irq"]) == 0x60000000 | guest
            assert get(symbols["vm_cpsr"]) == 0x92 | (guest & 0x40)
        else:
            assert [uc.reg_read(r) for r in REGS[:13]] == list(range(0x11220000, 0x1122000D))
            assert uc.reg_read(UC_ARM_REG_CPSR) == 0x6000001F

    for scene in ("ace", "city", "grass", "lazarus_grass"):
        for line in (0, 79, 80, 159, 160, 192, 193, 262):
            scanline(scene, line)
        for reason in ("unknown", "callback", "wrapper", "handler", "state"):
            if scene in ("grass", "lazarus_grass") and reason == "state":
                continue
            for flags in (2, 3):
                scanline(scene, 32, reason, flags=flags)
        for line in (79, 80, 160, 192, 193):
            scanline(scene, line, flags=3)
        # Preserve disabled flags. VCount, timers and VBlank alone use the guest.
        for flags, enabled in ((3, 2), (3, 1), (6, 7), (7, 7), (10, 11), (11, 11)):
            scanline(scene, 32, flags=flags, enabled=enabled)
        for flags in (2, 3):
            for reason in (None, "handler", "wrapper", "unknown", "slot"):
                scanline(scene, 32, reason, flags=flags, empty=True)
        scanline(scene, 32, flags=7, enabled=7, empty=True)
        scanline(scene, 32, flags=3, enabled=2, empty=True)
        scanline(scene, 32, flags=0x3FFE, enabled=2, empty=True)
        for reason in ("wrapper", None):
            scanline(scene, 32, reason, flags=3, empty=True, guest=0x5F)
    scanline("lazarus_grass", 80, "unmatched_leaf")
    results.append("Scanline checks: empty callback, grass scroll, split, shadow, acknowledgement, priority and fallback")
    report = {"elf": str(args.elf), "irq_stack_end": hex(symbols["dtcmIrqStackEnd"]),
              "callback_call_sites": 11, "results": results, "hardware_timing_tested": False}
    if args.output:
        args.output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
