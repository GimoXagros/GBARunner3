"""Exercise linked sound DMA with synthetic pointers, without any game data."""
import argparse
from pathlib import Path

from unicorn import Uc, UC_ARCH_ARM, UC_HOOK_MEM_READ, UC_MODE_ARM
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

    def get(addr, size=4):
        return int.from_bytes(cpu.mem_read(addr, size), "little")

    def call(name, *args, until=0x02010000):
        for reg, value in zip(REGS, args):
            cpu.reg_write(reg, value)
        cpu.reg_write(UC_ARM_REG_SP, 0x03007000)
        cpu.reg_write(UC_ARM_REG_LR, 0x02010000)
        cpu.emu_start(symbols[name], until, count=300)
        assert cpu.reg_read(UC_ARM_REG_PC) == until

    reads = []

    def track(uc, op, a, n, v, data):
        reads.extend(range(a, a + n))

    def test_channel(channel):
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
            return get(cur)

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

        if "patch_mixerSlot" not in symbols:  # Original toolchain, legacy ring only.
            return
        slots = symbols["dma_mixerSlots"]
        bit = 1 << channel
        direct = request - 36
        hook = cpu.hook_add(UC_HOOK_MEM_READ, track, begin=base, end=base + 1343)

        def burst():
            # Run the actual linked transfer through the ARM7 shared FIFO.
            offset = get(direct + 34, 2)
            put(direct + 32, offset, 2)  # ARM7 consumed the previous request.
            put(request, 1, 1)
            reads.clear()
            call("dma_dmaSound", channel)
            assert not get(request, 1)
            assert get(direct + 34, 2) == (offset + 4) % 8
            data = cpu.mem_read(direct, 32)
            return (data * 2)[4 * offset:4 * offset + 16]

        # A mismatched format still performs ordinary sound DMA, even in mode 2.
        cpu.mem_write(slots, bytes(16))
        cpu.mem_write(base, bytes(range(16)))
        assert start(2, length=224) == base
        assert burst() == bytes(range(16)) and get(cur) == base + 16
        assert start(2) == base
        put(slots + 4, 6)
        burst()  # First slot alone cannot start playback.
        assert not reads and get(cur) == base
        put(slots + 8, 6)
        put(direct + 34, 6, 2)  # Include FIFO wraparound.
        last = 95 if channel == 1 else -95
        for slot in range(3):
            ready = slots + 4 * (slot + 1)
            put(ready, 6)
            for i in range(28):
                src = base + slot * 448 + 16 * i
                if i == 7:
                    assert start(2) == src
                chunk = bytes([slot * 28 + i] * 15 + [last & 255])
                cpu.mem_write(src, chunk)
                assert burst() == chunk
                assert get(cur) == base + (src + 16 - base) % 1344
                assert get(ready) == (6 if i < 27 else 6 ^ bit)

        # Only the opposite channel's bit remains. Fade, then wait in silence
        # without fetching a stale burst or rewinding the source on rearm.
        assert start(2) == base
        fade = burst()
        assert not reads and get(cur) == base and get(slots + 4) == (6 ^ bit)
        assert fade == bytes((last * i >> 4) & 255 for i in range(15, -1, -1))
        put(slots + 4, 0)
        assert burst() == bytes(16) and not reads and get(cur) == base
        put(slots + 4, 6)
        cpu.mem_write(base, bytes(range(16)))
        assert burst() == bytes(range(16)) and reads and get(cur) == base + 16
        # A producer can revoke a slot mid-frame. Rearm must retain the offset.
        put(slots + 4, 0)
        burst()
        assert not reads and get(cur) == base + 16 and start(2) == base + 16
        put(slots + 4, bit)
        cpu.mem_write(base + 16, bytes(range(16, 32)))
        assert burst() == bytes(range(16, 32)) and get(cur) == base + 32
        cpu.hook_del(hook)
        # The next legacy check stops at the transfer entry. Unicorn cached
        # that block for full execution above, so discard the old stop point.
        cpu.ctl_flush_tb()
        return start, burst, base, cur

    channels = [test_channel(1), test_channel(2)]
    if "patch_mixerSlot" in symbols:
        slots = symbols["dma_mixerSlots"]
        cpu.hook_add(UC_HOOK_MEM_READ, track, begin=channels[0][2], end=channels[1][2] + 1343)
        zero = bytes(16)
        quiet = (zero, zero)

        def restart():
            for start, _, base, _ in channels:
                assert start(2, length=224) == base
                assert start(2) == base
            put(slots + 8, 6)  # Prime both readers.

        def stereo(pair=None):
            output = []
            for ch, (start, burst, base, cur) in enumerate(channels):
                src = get(cur)
                slot, offset = divmod(src - base, 448)
                ready = slots + 4 * (slot + 1)
                if not ch:
                    put(ready, 6 if pair else 0)
                if pair:
                    cpu.mem_write(src, pair[ch])
                    if offset == 112:
                        assert start(2) == src
                output.append(burst())
                assert sorted(reads) == (list(range(src, src + 16)) if pair else [])
                assert get(cur) == (base + (src + 16 - base) % 1344 if pair else src)
            return tuple(output)

        restart()
        # One nonzero byte on either side prevents reserve growth.
        for i in range(16):
            mark = (1 << (8 * i)).to_bytes(16, "little")
            for pair in ((mark, zero), (zero, mark)):
                assert stereo(pair) == pair
        assert stereo(quiet) == quiet
        assert stereo((mark, mark)) == quiet
        restart()  # A mismatched restart must discard the queued marker.
        assert stereo((mark, mark)) == (mark, mark)

        # A request arriving inside the guest's 0x8440 rearm window
        # cannot read past the current credit or bypass queued samples.
        assert stereo(quiet) == quiet
        for ch in (1, 2):
            put(symbols["emu_ioRegisters"] + 0xba + 12 * ch, 0x8440, 2)
        assert stereo((mark, mark)) == quiet
        for start, _, base, cur in channels:
            assert start(2) == get(cur) == base + 48
        assert stereo() == (mark, mark)
        restart()
        # Explicit FIFO resets drop queued samples. A non-burst-aligned
        # cursor from another DMA mode must not carry into the guest ring.
        assert stereo(quiet) == quiet
        assert stereo((mark, mark)) == quiet
        for index, (start, _, base, cur) in enumerate(channels):
            call("dma_resetSoundReserve", index)
        assert stereo((mark, mark)) == (mark, mark)
        for start, _, base, cur in channels:
            put(cur, base + 1340)
            assert start(2) == base
        restart()
        # Discover the bounded delay at the FIFO, without depending on the
        # reserve layout. Force multiple wraps of the reserve and guest ring.
        span = 6 * 84
        for _ in range(span):
            assert stereo(quiet) == quiet
        sent = [tuple(i.to_bytes(2, "little") + bytes([s & 255]) * 14 for s in (95, -95))
                for i in range(span)]
        played = [stereo(pair) for pair in sent]
        delay = played.index(sent[0])
        assert delay == 2 * (448 // 16) and played[:delay] == [quiet] * delay
        played.extend(stereo() for _ in range(delay))
        assert played[delay:] == sent
        assert stereo() == tuple(bytes((s * i >> 4) & 255 for i in range(15, -1, -1))
                                 for s in (95, -95))
        assert stereo() == quiet
        assert stereo(sent[0]) == sent[0]
        print("Both channels passed slot credits, stereo reserve, signed fade and fresh resume checks")
    print("Both channels passed ring wrap, restart jitter, inactive request and fallback checks")


if __name__ == "__main__":
    main()
