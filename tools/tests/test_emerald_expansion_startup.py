#!/usr/bin/env python3
"""Run the production RHHEXP startup selector, optionally inspecting local ROMs."""
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "code/core/arm9/source"
ORIGINAL = [int(x, 16) for x in json.loads((ROOT / "configs/BPEE00.json").read_text())
            ["runSettings"]["jitPatchAddresses"]]
TRANSFERS = (0xE129F000, 0xE129F000, 0xE14F0000, 0xE10F3000,
             0xE129F003, 0xE10F3000, 0xE129F003, 0xE169F000)
START = 0x240


def fixture():
    rom = bytearray(START + 36)
    rom[0xAC:0xB0] = b"BPEE"
    rom[0x204:0x20A] = b"RHHEXP"
    struct.pack_into("<I", rom, 0, 0xEA000000 | ((START - 8) // 4))
    struct.pack_into("<9I", rom, START, *TRANSFERS, 0xE12FFF1E)
    return rom


def main():
    with tempfile.TemporaryDirectory() as temp:
        work = Path(temp)
        exe = work / ("probe.exe" if os.name == "nt" else "probe")
        subprocess.run([os.getenv("CXX", "g++"), "-std=c++17", "-Wall", "-Wextra", "-Werror",
                        "-I", str(ROOT / "tools/tests/host"), "-I", str(SOURCE),
                        str(ROOT / "tools/tests/host/emerald_expansion_startup.cpp"),
                        str(SOURCE / "Patches/EmeraldExpansionStartup.cpp"), "-o", str(exe)], check=True)

        def run(rom, configured=ORIGINAL, enabled=True):
            (work / "prefix.bin").write_bytes(rom)
            output = subprocess.check_output([str(exe), str(int(enabled)), *map(hex, configured)],
                                             cwd=work, text=True)
            return [int(x, 16) for x in output.split()]

        valid = fixture()
        expected = [0x08000000 + START + i*4 for i in range(8)]
        assert run(valid) == expected
        assert run(valid, enabled=False) == ORIGINAL and run(valid, []) == []
        custom = ORIGINAL[:-1] + [0x08001000]
        assert run(valid, custom) == custom
        assert run(valid[:0x209]) == ORIGINAL and run(b"") == ORIGINAL
        for pos in (0xAC, 0x205):
            rom = valid.copy()
            rom[pos] ^= 1
            assert run(rom) == ORIGINAL
        for entry in (0xEA7FFFFF, 0xEAFFFFFD, 0xEA000000, 0xEB00008E, 0x1A00008E):
            rom = valid.copy()
            struct.pack_into("<I", rom, 0, entry)
            assert run(rom) == []
        assert run(valid[:-1]) == []
        for pos, word in ((START, 0xE12FFF1E), (START+8, 0xE10F0000),
                          (START+12, 0x1E000000), (START+16, 0xE328F001)):
            rom = valid.copy()
            struct.pack_into("<I", rom, pos, word)
            assert run(rom) == []
        assert run(valid[:-4] + struct.pack("<2I", TRANSFERS[-1], 0xE12FFF1E)) == []
        assert run(valid[:-4] + bytes(0x400) + valid[-4:]) == []
        outside = 0x200000
        rom = valid[:START] + bytes(outside - START) + valid[START:]
        struct.pack_into("<I", rom, 0, 0xEA000000 | ((outside - 8) // 4))
        assert run(rom) == []
        print("PASS: relocated list, overrides, region bounds, short reads, opcode order and terminator")
        for arg in sys.argv[1:]:
            path = Path(arg)
            with path.open("rb") as source:
                rom = source.read(0x200000)
            addresses = run(rom)
            mode = "unchanged" if addresses == ORIGINAL else "relocated" if addresses else "dynamic"
            print(f"{path.name}: {mode} {' '.join(map(hex, addresses))}")


if __name__ == "__main__":
    main()
