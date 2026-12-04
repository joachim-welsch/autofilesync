#!/usr/bin/env python3
"""Builds icons/afs.ico, the icon of the Windows program and installer, from the picture in afs_artwork.py.

Seven sizes, each stored as a PNG image. The order is fixed because INSTALL-Linux.md addresses the 256x256 image as
'icons/afs.ico[6]'. Every size is the same picture scaled down; none is drawn by hand.

The tile covers 194 of 256 pixels, the share it has had since the icon was replaced on 2026-11-13, so a rebuilt
file shows the icon in the size users know. (The first icon filled 240 of 256; raise TILE_RATIO to bring the tile
closer to the edge.)

Usage: make_ico.py [target]   - without a target icons/afs.ico is overwritten
"""
import struct, sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import afs_artwork

TILE_RATIO = 194 / 256
SIZES = (16, 24, 32, 48, 64, 128, 256)      # 256 must stay at index 6, see above

def main():
    target = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parent / 'afs.ico'
    images = [afs_artwork.png(afs_artwork.render(size, TILE_RATIO)) for size in SIZES]
    offset = 6 + 16 * len(images)
    directory = b''
    for size, image in zip(SIZES, images):
        edge = 0 if size == 256 else size     # 256 is encoded as zero in the directory
        directory += struct.pack('<BBBBHHII', edge, edge, 0, 0, 1, 32, len(image), offset)
        offset += len(image)
        print(f'  {size}x{size} ({len(image)} bytes)')
    target.write_bytes(struct.pack('<HHH', 0, 1, len(images)) + directory + b''.join(images))
    print(f'wrote {target} ({target.stat().st_size} bytes)')

if __name__ == '__main__':
    sys.exit(main())
