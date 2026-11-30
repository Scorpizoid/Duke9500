# port7.py - one-off: GCC 2.9's cc1 overflows its stack at -O on the sprite-crossing test in
# hitscan (hstest.bat: removing it or -fno-inline both cure it). The test moves to a function.
import re

P = 'Duke9500/engine.c'
s = open(P, encoding='latin-1', newline='').read()

block = re.compile(
    r'( *)if \(\((y\d)\^(y\d)\) < 0\)\r\n'
    r' *\{\r\n'
    r' *if \(\((x\d)\^(x\d)\) < 0\) clipyou \^= \(\4\*\3<\5\*\2\)\^\(\2<\3\);\r\n'
    r' *else if \(\4 >= 0\) clipyou \^= 1;\r\n'
    r' *\}\r\n')
s, n = block.subn(lambda m: '%sclipyou ^= edgecrossing(%s,%s,%s,%s);\r\n'
                  % (m.group(1), m.group(4), m.group(2), m.group(5), m.group(3)), s)
assert n == 8, n

helper = ('/* Duke9500: not inlined. Written out in hitscan, this test overflows cc1\'s stack at -O. */\r\n'
          'static int edgecrossing(int32_t x1, int32_t y1, int32_t x2, int32_t y2)\r\n'
          '{\r\n'
          '    if ((y1^y2) >= 0) return 0;\r\n'
          '    if ((x1^x2) < 0) return (x1*y2<x2*y1)^(y1<y2);\r\n'
          '    return x1 >= 0;\r\n'
          '}\r\n\r\n\r\n')
key = 'int hitscan(int32_t xs,'
assert s.count(key) == 1
s = s.replace(key, helper + key)
open(P, 'w', encoding='latin-1', newline='').write(s)
print('replaced', n)
