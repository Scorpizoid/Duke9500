# topng.py NAME OUT.png - a hoststub.c .raw/.pal shot as the phone shows it: each pixel of the
# 320-wide game buffer doubled across, on a 640x200 screen, RGB565 like the 9500's framebuffer.
import struct, sys
from PIL import Image
name, out = sys.argv[1], sys.argv[2]
d = open(name + '.raw', 'rb').read()
w, h = struct.unpack('<ii', d[:8])
pal = bytearray(open(name + '.pal', 'rb').read())
for i in range(256):
    r, g, b = pal[i * 3:i * 3 + 3]
    pal[i * 3] = (r >> 3) * 255 // 31
    pal[i * 3 + 1] = (g >> 2) * 255 // 63
    pal[i * 3 + 2] = (b >> 3) * 255 // 31
im = Image.frombytes('P', (w, h), d[8:8 + w * h])
im.putpalette(bytes(pal))
im = im.resize((640, h), Image.NEAREST)
im.save(out, optimize=True)
