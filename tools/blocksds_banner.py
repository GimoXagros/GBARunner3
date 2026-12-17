"""Encode the repository's indexed icon without ndstool's palette remapping."""
from pathlib import Path
import struct
import sys

from validate_nds_banner import TITLE, crc16, require


def banner(icon):
    require(icon[:2] == b"BM" and struct.unpack_from("<IiiHHI", icon, 14) ==
            (40, 32, 32, 1, 4, 0), "Expected an uncompressed 32x32 4-bit BMP")
    start = struct.unpack_from("<I", icon, 10)[0]
    data = bytearray()
    for ty in range(0, 32, 8):
        for tx in range(0, 16, 4):
            for y in range(ty, ty + 8):
                row = start + (31 - y) * 16 + tx
                for pair in icon[row:row + 4]:
                    data.append((pair >> 4) | ((pair & 15) << 4))
    for b, g, r, _ in struct.iter_unpack("BBBB", icon[54:118]):
        data.extend(struct.pack("<H", (r >> 3) | (g >> 3) << 5 | (b >> 3) << 10))
    data.extend(TITLE.encode("utf-16le").ljust(256, b"\0") * 6)
    require(len(data) == 0x820, "Invalid banner length")
    return struct.pack("<HH28x", 1, crc16(data)) + data


if __name__ == "__main__":
    Path(sys.argv[2]).write_bytes(banner(Path(sys.argv[1]).read_bytes()))
