#!/usr/bin/env python3
import math
import os
import shutil
import struct
import subprocess
import sys
import zlib
from pathlib import Path

def write_png_rgba(path: Path, width: int, height: int, pixels: bytearray) -> None:
    raw = bytearray()
    stride = width * 4
    for y in range(height):
        raw.append(0)  # Filter type 0 (None)
        raw.extend(pixels[y * stride : (y + 1) * stride])

    compressed = zlib.compress(bytes(raw), level=6)

    def chunk(tag: bytes, data: bytes) -> bytes:
        crc = zlib.crc32(tag + data) & 0xFFFFFFFF
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", crc)

    ihdr = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    png_bytes = (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", ihdr)
        + chunk(b"IDAT", compressed)
        + chunk(b"IEND", b"")
    )
    path.write_bytes(png_bytes)

def render_icon_pixels(size: int) -> bytearray:
    buf = bytearray(size * size * 4)
    half = size * 0.5
    radius = size * 0.42
    corner = size * 0.16

    # Quadrant palette: Word (Blue), Sheets (Emerald), Slides (Amber/Coral), Mail (Cyan)
    quads = [
        (42, 118, 246),   # Top-left: BriansWord
        (24, 178, 118),   # Top-right: BriansSheets
        (238, 112, 66),   # Bottom-left: BriansSlides
        (0, 196, 224),    # Bottom-right: BriansMail
    ]

    for y in range(size):
        dy = abs(y + 0.5 - half)
        for x in range(size):
            dx = abs(x + 0.5 - half)
            idx = (y * size + x) * 4

            # Rounded rectangle SDF
            qx = dx - (radius - corner)
            qy = dy - (radius - corner)
            outside = math.hypot(max(qx, 0.0), max(qy, 0.0)) + min(max(qx, qy), 0.0) - corner

            if outside > 1.0:
                continue

            alpha = int(max(0.0, min(1.0, 1.0 - outside)) * 255.0)

            # Outer metallic bezel
            if outside > -size * 0.025:
                r, g, b = 34, 42, 58
            else:
                # 4-tile suite emblem inside dark slate canvas
                nx = (x + 0.5) / size
                ny = (y + 0.5) / size
                in_tile_x = (0.22 <= nx <= 0.46) or (0.54 <= nx <= 0.78)
                in_tile_y = (0.22 <= ny <= 0.46) or (0.54 <= ny <= 0.78)
                if in_tile_x and in_tile_y:
                    q_idx = (2 if ny > 0.5 else 0) + (1 if nx > 0.5 else 0)
                    r, g, b = quads[q_idx]
                else:
                    r, g, b = 18, 24, 36

            buf[idx] = r
            buf[idx + 1] = g
            buf[idx + 2] = b
            buf[idx + 3] = alpha

    return buf

def main() -> int:
    if len(sys.argv) < 2:
        print("Usage: generate_icns.py <output.icns>")
        return 1

    out_icns = Path(sys.argv[1]).resolve()
    out_icns.parent.mkdir(parents=True, exist_ok=True)

    iconset_dir = out_icns.parent / "BriansOfficeSuite.iconset"
    if iconset_dir.exists():
        shutil.rmtree(iconset_dir)
    iconset_dir.mkdir(parents=True)

    specs = [
        ("icon_16x16.png", 16),
        ("icon_16x16@2x.png", 32),
        ("icon_32x32.png", 32),
        ("icon_32x32@2x.png", 64),
        ("icon_128x128.png", 128),
        ("icon_128x128@2x.png", 256),
        ("icon_256x256.png", 256),
        ("icon_256x256@2x.png", 512),
        ("icon_512x512.png", 512),
        ("icon_512x512@2x.png", 1024),
    ]

    for filename, px in specs:
        pixels = render_icon_pixels(px)
        write_png_rgba(iconset_dir / filename, px, px, pixels)

    subprocess.run(["iconutil", "-c", "icns", str(iconset_dir), "-o", str(out_icns)], check=True)
    shutil.rmtree(iconset_dir)
    print(f"Generated macOS app icon: {out_icns}")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
