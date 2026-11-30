# port8.py - one-off: GCC 2.9's cc1 overflows its stack in hitscan (-O) and drawmapview (-O2), and
# only -fno-inline cures it. Both work out a floor sprite's corners with chains of inlined
# multiplies, as getzrange does. These blocks now call out-of-line copies of the multiplies.
import re

P = 'Duke9500/engine.c'
s = open(P, encoding='latin-1', newline='').read().split('\r\n')

n = 0
for first, last in ((6521, 6530), (7894, 7903), (8820, 8829)):
    for i in range(first - 1, last):
        line = s[i]
        line = re.sub(r'\bdmulscale16\(', 'dmulscale16x(', line)
        line = re.sub(r'\bmulscale16\(', 'mulscale16x(', line)
        line = re.sub(r'\bmulscale\((\w+),(\w+),16\)', r'mulscale16x(\1,\2)', line)
        if line != s[i]:
            n += 1
        s[i] = line
assert n == 18, n

i = s.index('/* Duke9500: not inlined. Written out in hitscan, this test overflows cc1\'s stack at -O. */')
s[i:i] = ['/* Duke9500: not inlined, for the floor sprite corners in hitscan, getzrange and drawmapview.',
          '   Chains of the inlined multiplies there overflow cc1\'s stack. */',
          'static int32_t mulscale16x(int32_t a, int32_t b)',
          '{',
          '    return mulscale16(a,b);',
          '}',
          '',
          'static int32_t dmulscale16x(int32_t a, int32_t b, int32_t c, int32_t d)',
          '{',
          '    return dmulscale16(a,b,c,d);',
          '}',
          '',
          '']
open(P, 'w', encoding='latin-1', newline='').write('\r\n'.join(s))
print('changed', n)
