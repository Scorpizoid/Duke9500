# port11.py - one-off: drawoverheadmap in menues.c overflows cc1's stack at -O, as drawmapview did.
# It is the automap too, so speed matters little: it calls ordinary copies of its multiplies.
import re

P = 'Duke9500/menues.c'
s = open(P, encoding='latin-1', newline='').read()

start = s.index('void drawoverheadmap(int32_t cposx, int32_t cposy, int32_t czoom, short cang)')
end = s.index('void endanimsounds(int32_t fr)')
body = s[start:end]

# mulscale(a,b,16): one argument has nested brackets, so these are spelled out
n = 0
for old, new in (('mulscale(ox,xvect,16)', 'mapmulscale16(ox,xvect)'),
                 ('mulscale(oy,yvect,16)', 'mapmulscale16(oy,yvect)'),
                 ('mulscale(oy,xvect2,16)', 'mapmulscale16(oy,xvect2)'),
                 ('mulscale(ox,yvect2,16)', 'mapmulscale16(ox,yvect2)'),
                 ('mulscale(czoom*(sprite[ps[p].i].yrepeat+j),yxaspect,16)',
                  'mapmulscale16(czoom*(sprite[ps[p].i].yrepeat+j),yxaspect)')):
    assert body.count(old) == 1, old
    body = body.replace(old, new)
    n += 1

body, a = re.subn(r'\bdmulscale16\(', 'mapdmulscale16(', body)
body, b = re.subn(r'\bmulscale16\(', 'mapmulscale16(', body)
print('generic', n, 'dmul', a, 'mul', b)
assert not re.search(r'(?<![a-z0-9_])(mulscale|dmulscale|divscale|nsqrtasm)\d*\(', body)

helpers = ('/* Duke9500: drawoverheadmap overflows cc1\'s stack with these inlined. It is only the automap. */\r\n'
           'static int32_t mapmulscale16(int32_t a, int32_t b)\r\n{\r\n    return mulscale16(a,b);\r\n}\r\n\r\n'
           'static int32_t mapdmulscale16(int32_t a, int32_t b, int32_t c, int32_t d)\r\n{\r\n    return dmulscale16(a,b,c,d);\r\n}\r\n\r\n\r\n')
s = s[:start] + helpers + body + s[end:]
open(P, 'w', encoding='latin-1', newline='').write(s)
