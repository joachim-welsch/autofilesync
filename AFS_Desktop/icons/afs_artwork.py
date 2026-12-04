"""The AutoFileSync program icon in any size, for make_ico.py and make_icns.py.

The picture is icons/afs_tile.png: the tile of the icon (two folders with arrows on a light rounded square), cut out
of the 1278x1230 original on 2026-12-04 without that picture's ragged shadow. It is a bitmap, so 935x880 pixels are
all there is - enough for the 824 points the tile gets on the 1024 pixel canvas of macOS. The tile is not quite
square; its proportions are kept.

Every size is drawn the same way, so all platforms show the same picture: the tile is laid centred on a 1024 pixel
canvas, where it covers tile_ratio of the width, gets a soft shadow, and the canvas is scaled down. Callers pick the
tile's share of the canvas: macOS lays app icons out on 824 of 1024 points, the Windows icon keeps the share the
tile has had in afs.ico. Needs Pillow.
"""
import io
from pathlib import Path
from PIL import Image, ImageFilter

TILE = Path(__file__).resolve().parent / 'afs_tile.png'
CANVAS = 1024
SHADOW_OFFSET, SHADOW_BLUR, SHADOW_OPACITY = 10, 10, 0.3    # in canvas pixels: downwards, radius, share of black
_canvases = {}

def canvas(tile_ratio):
    """The icon on the 1024 pixel canvas, RGBA."""
    if tile_ratio not in _canvases:
        tile = Image.open(TILE).convert('RGBA')
        width = round(CANVAS * tile_ratio)
        height = round(tile.height * width / tile.width)
        # scaled with premultiplied alpha: straight alpha would smear the colour of transparent pixels into the edge
        tile = tile.convert('RGBa').resize((width, height), Image.LANCZOS).convert('RGBA')
        left, top = (CANVAS - width) // 2, (CANVAS - height) // 2
        alpha = Image.new('L', (CANVAS, CANVAS), 0)
        alpha.paste(tile.getchannel('A'), (left, top + SHADOW_OFFSET))
        alpha = alpha.filter(ImageFilter.GaussianBlur(SHADOW_BLUR)).point(lambda v: round(v * SHADOW_OPACITY))
        picture = Image.new('RGBA', (CANVAS, CANVAS), (0, 0, 0, 0))
        picture.putalpha(alpha)
        layer = Image.new('RGBA', (CANVAS, CANVAS), (0, 0, 0, 0))
        layer.paste(tile, (left, top))
        _canvases[tile_ratio] = Image.alpha_composite(picture, layer)
    return _canvases[tile_ratio]

def render(size, tile_ratio):
    """The icon as an RGBA image of size x size pixels, the tile covering tile_ratio of the width."""
    picture = canvas(tile_ratio)
    return picture if size == CANVAS else picture.convert('RGBa').resize((size, size), Image.LANCZOS).convert('RGBA')

def png(image):
    buffer = io.BytesIO()
    image.save(buffer, 'PNG', optimize=True)
    return buffer.getvalue()
