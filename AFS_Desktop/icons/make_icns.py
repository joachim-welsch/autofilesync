#!/usr/bin/env python3
"""Builds icons/afs.icns, the icon the macOS application bundle carries, from the picture in afs_artwork.py.

macOS lays app icons out on a grid where the artwork covers 824 of 1024 points; filling the whole canvas makes the
icon look oversized next to every other icon in the Dock.

The file holds the same entries iconutil writes for a complete iconset, so it needs neither macOS nor iconutil:
PNG images for 32 to 1024 pixels and the ARGB format for the 16 and 32 pixel images at single resolution.
"""
import struct, sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import afs_artwork

TILE_RATIO = 824 / 1024
# entry type, edge in pixels; in the order iconutil uses
ENTRIES = [(b'ic12', 64), (b'ic07', 128), (b'ic13', 256), (b'ic08', 256), (b'ic04', 16), (b'ic14', 512),
           (b'ic09', 512), (b'ic05', 32), (b'ic10', 1024), (b'ic11', 32)]
ARGB = (b'ic04', b'ic05')

def rle(channel):
    """The run-length code of the icns format: a byte below 128 announces that many + 1 literal bytes, a byte from
    128 on repeats the following byte (that value - 125) times, 3 to 130."""
    out, literal, i = bytearray(), bytearray(), 0
    def flush():
        for start in range(0, len(literal), 128):
            part = literal[start:start + 128]
            out.append(len(part) - 1); out.extend(part)
        literal.clear()
    while i < len(channel):
        run = 1
        while i + run < len(channel) and channel[i + run] == channel[i] and run < 130: run += 1
        if run >= 3:
            flush(); out.append(run + 125); out.append(channel[i])
        else:
            literal.extend(channel[i:i + run])
        i += run
    flush()
    return bytes(out)

def argb(image):
    r, g, b, a = (band.tobytes() for band in image.split())
    return b'ARGB' + b''.join(rle(channel) for channel in (a, r, g, b))

def main():
    images, body = {}, b''
    for kind, edge in ENTRIES:
        if edge not in images: images[edge] = afs_artwork.render(edge, TILE_RATIO)
        data = argb(images[edge]) if kind in ARGB else afs_artwork.png(images[edge])
        body += kind + struct.pack('>I', len(data) + 8) + data
        print(f'  {kind.decode()} {edge}x{edge} ({len(data)} bytes)')
    target = Path(__file__).resolve().parent / 'afs.icns'
    target.write_bytes(b'icns' + struct.pack('>I', len(body) + 8) + body)
    print(f'wrote {target} ({target.stat().st_size} bytes)')

if __name__ == '__main__':
    sys.exit(main())
