# port10.py - one-off: drawmapview still overflows cc1's stack, and -fno-inline cures it. It is
# the automap, so speed matters little: it calls ordinary copies of its inlined helpers.
import re

P = 'Duke9500/engine.c'
s = open(P, encoding='latin-1', newline='').read()

start = s.index('void drawmapview(int32_t dax, int32_t day, int32_t zoome, short ang)')
end = s.index('void clearview(int32_t dacol)')
body = s[start:end]

body, a = re.subn(r'\bdmulscale(\d+)\(', r'mapdmulscale(\1,', body)
body, b = re.subn(r'\bmulscale(\d+)\(', r'mapmulscale(\1,', body)
body, c = re.subn(r'\bdivscale(\d+)\(', r'mapdivscale(\1,', body)
body, d = re.subn(r'\bmulscale\((\w+),(\w+),(\w+)\)', r'mapmulscale(\3,\1,\2)', body)
body, e = re.subn(r'\bnsqrtasm\(', 'mapnsqrt(', body)
body, f = re.subn(r'\bgetclipmask\(', 'mapclipmask(', body)
print('dmul', a, 'mul', b, 'div', c, 'generic', d, 'sqrt', e, 'clip', f)
assert not re.search(r'(?<![a-z0-9_])(mulscale|dmulscale|divscale|nsqrtasm|getclipmask|klabs|ksgn|sgn|mul3|mul5|mul9|krecip)\d*\(', body)

helpers = ('/* Duke9500: drawmapview overflows cc1\'s stack with these inlined. It is only the automap. */\r\n'
           'static int32_t mapmulscale(int32_t n, int32_t a, int32_t b)\r\n{\r\n    return mulscale(a,b,n);\r\n}\r\n\r\n'
           'static int32_t mapdmulscale(int32_t n, int32_t a, int32_t b, int32_t c, int32_t d)\r\n{\r\n    return dmulscale(a,b,c,d,n);\r\n}\r\n\r\n'
           'static int32_t mapdivscale(int32_t n, int32_t a, int32_t b)\r\n{\r\n    return divscale(a,b,n);\r\n}\r\n\r\n'
           'static int32_t mapnsqrt(uint32_t a)\r\n{\r\n    return nsqrtasm(a);\r\n}\r\n\r\n'
           'static int32_t mapclipmask(int32_t a, int32_t b, int32_t c, int32_t d)\r\n{\r\n    return getclipmask(a,b,c,d);\r\n}\r\n\r\n\r\n')
s = s[:start] + helpers + body + s[end:]
open(P, 'w', encoding='latin-1', newline='').write(s)
