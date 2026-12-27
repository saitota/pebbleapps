import struct
import zlib
from pathlib import Path

RING = (0x55, 0x55, 0x55)
BUTTON = (0xFF, 0x00, 0x55)
SAMPLES = 4

OUT = Path(__file__).resolve().parent.parent
ICONS = {
    "watch/resources/images/menu_icon.png": 25,
    "store/icon_80.png": 80,
    "store/icon_144.png": 144,
}


def color_at(x, y):
    cx, cy = 0.5, 0.56
    d2 = (x - cx) ** 2 + (y - cy) ** 2
    if 0.40 <= x <= 0.60 and 0.04 <= y <= 0.22:
        return BUTTON
    if 0.27 ** 2 <= d2 <= 0.42 ** 2:
        return RING
    return None


def pixels(size):
    rows = []
    for py in range(size):
        row = bytearray()
        for px in range(size):
            hits = {}
            for sy in range(SAMPLES):
                for sx in range(SAMPLES):
                    c = color_at((px + (sx + 0.5) / SAMPLES) / size, (py + (sy + 0.5) / SAMPLES) / size)
                    if c:
                        hits[c] = hits.get(c, 0) + 1
            if sum(hits.values()) * 2 >= SAMPLES * SAMPLES:
                row += bytes(max(hits, key=hits.get)) + b"\xff"
            else:
                row += b"\x00\x00\x00\x00"
        rows.append(bytes(row))
    return rows


def png(size):
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    raw = b"".join(b"\x00" + row for row in pixels(size))
    header = struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")


for path, size in ICONS.items():
    target = OUT / path
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(png(size))
    print(target.relative_to(OUT), size)
