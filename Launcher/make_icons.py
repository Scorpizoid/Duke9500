# make_icons.py - builds the Desk icons for the Duke9500 launcher from Duke's own art.
#
# Duke's face (tile 2452, DUKEICON) on the red sky of the cover picture (tile 2493, BETASCREEN),
# darkened, at the two Series 80 sizes: appicon_64x50.bmp (Desk) and appicon_25x20.bmp (small),
# 24-bit; bmconv makes them c16 at build time.
# Masks: black = icon, white = transparent (the SDK's convention, as in NES9500 and Quake9500);
# only the corners are transparent, to round the tile off.
#
#   python make_icons.py path\to\duke3d.grp

import os, struct, sys
from PIL import Image, ImageEnhance

here = os.path.dirname(os.path.abspath(__file__))
g = open(sys.argv[1], 'rb').read()
assert g[:12] == b'KenSilverman', 'not a GRP file'

count = struct.unpack('<i', g[12:16])[0]
files = {}
pos = 16 + 16 * count
for i in range(count):
    e = g[16 + i * 16:32 + i * 16]
    size = struct.unpack('<i', e[12:16])[0]
    files[e[:12].split(b'\0')[0].decode().upper()] = (pos, size)
    pos += size

ofs = files['PALETTE.DAT'][0]
palette = [(g[ofs + i * 3] * 4, g[ofs + i * 3 + 1] * 4, g[ofs + i * 3 + 2] * 4) for i in range(256)]

tiles = {}
for k in range(20):
    name = 'TILES%03d.ART' % k
    if name not in files:
        break
    ofs = files[name][0]
    _, _, first, last = struct.unpack('<iiii', g[ofs:ofs + 16])
    n = last - first + 1
    widths = struct.unpack('<%dh' % n, g[ofs + 16:ofs + 16 + 2 * n])
    heights = struct.unpack('<%dh' % n, g[ofs + 16 + 2 * n:ofs + 16 + 4 * n])
    p = ofs + 16 + 8 * n
    for i in range(n):
        tiles[first + i] = (widths[i], heights[i], p)
        p += widths[i] * heights[i]


def tile(num):
    w, h, p = tiles[num]
    im = Image.new('RGBA', (w, h))
    im.putdata([(0, 0, 0, 0) if g[p + x * h + y] == 255 else palette[g[p + x * h + y]] + (255,)
                for y in range(h) for x in range(w)])
    return im


face = tile(2452)
face = face.crop(face.getbbox())
cover = tile(2493).convert('RGB')


def make(w, h, corner):
    icon = cover.crop((0, 0, int(60 * w / h), 60)).resize((w, h), Image.LANCZOS)
    icon = ImageEnhance.Brightness(icon).enhance(0.7)
    s = h * 0.92 / face.height
    f = face.resize((int(face.width * s), int(face.height * s)), Image.LANCZOS)
    icon.paste(f, ((w - f.width) // 2, (h - f.height) // 2), f)
    icon.save(os.path.join(here, 'appicon_%dx%d.bmp' % (w, h)))
    # rounded corners: a quarter circle of radius 'corner' cut from each
    mk = Image.new('RGB', (w, h), (0, 0, 0))
    for y in range(h):
        for x in range(w):
            dx = max(corner - x - 0.5, x + 0.5 - (w - corner), 0)
            dy = max(corner - y - 0.5, y + 0.5 - (h - corner), 0)
            if dx and dy and dx * dx + dy * dy > corner * corner:
                mk.putpixel((x, y), (255, 255, 255))
    mk.save(os.path.join(here, 'appicon_%dx%d_mask.bmp' % (w, h)))
    print('appicon_%dx%d.bmp + mask' % (w, h))


make(64, 50, 4)
make(25, 20, 2)
