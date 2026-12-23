#!/usr/bin/env python3
"""Makes docs/images/oled/*.png: every screen of the status display, drawn by the firmware code (ADR-061).

Not part of the build: the pictures are committed. Run it again after a change of the screens.
Build first: cmake -S host -B build-host -G Ninja && cmake --build build-host --target gc_oled_screens
Usage: scripts/gen_oled_images.py [path to gc_oled_screens]
"""

import pathlib
import struct
import subprocess
import sys
import zlib

ROOT = pathlib.Path(__file__).resolve().parents[1]
OUT = ROOT / "docs/images/oled"
W, H = 128, 64
SCALE = 4
BORDER = 6  # dark margin around the image, in display pixels
GAP = 3  # between the screens of the overview
PALETTE = bytes((0x0B, 0x0E, 0x12, 0xE6, 0xF4, 0xFF, 0xFF, 0xFF, 0xFF))  # off, on, gap
ALPHA = bytes((255, 255, 0))  # the gap is transparent
OVERVIEW = ["watering", "alarm", "next", "sensor", "clock", "info"]


def unpack(frame: bytes) -> list[list[int]]:
    """Rows of 0/1. Memory layout of the SH1106: 8 pages of 128 columns, topmost pixel in bit 0."""
    rows = [[frame[y // 8 * W + x] >> (y % 8) & 1 for x in range(W)] for y in range(H)]
    side = [0] * BORDER
    empty = [[0] * (W + 2 * BORDER) for _ in range(BORDER)]
    return empty + [side + r + side for r in rows] + empty


def chunk(kind: bytes, data: bytes) -> bytes:
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))


def write_png(path: pathlib.Path, rows: list[list[int]]) -> None:
    raw = bytearray()
    for r in rows:
        line = bytes(v for v in r for _ in range(SCALE))
        raw += (b"\0" + line) * SCALE
    head = struct.pack(">IIBBBBB", len(rows[0]) * SCALE, len(rows) * SCALE, 8, 3, 0, 0, 0)
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", head) + chunk(b"PLTE", PALETTE) + chunk(b"tRNS", ALPHA)
                     + chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b""))


def main() -> int:
    tool = sys.argv[1] if len(sys.argv) > 1 else str(ROOT / "build-host/simulator/gc_oled_screens")
    lines = subprocess.run([tool], check=True, capture_output=True, text=True).stdout.splitlines()
    screens = {name: unpack(bytes.fromhex(data)) for name, data in (ln.split(" ") for ln in lines)}
    OUT.mkdir(parents=True, exist_ok=True)
    for name, rows in screens.items():
        write_png(OUT / f"{name}.png", rows)
    sheet: list[list[int]] = []
    for i in range(0, len(OVERVIEW), 3):
        band = [a + [2] * GAP + b + [2] * GAP + c for a, b, c in zip(*(screens[n] for n in OVERVIEW[i:i + 3]), strict=True)]
        sheet += ([[2] * len(band[0])] * GAP if sheet else []) + band
    write_png(OUT / "overview.png", sheet)
    print(f"{len(screens)} screens and overview.png in {OUT.relative_to(ROOT)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
