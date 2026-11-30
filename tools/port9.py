# port9.py - one-off: mulscale1..32, dmulscale1..32 and tmulscale1..32 do their shift inside the
# asm, so cc1 sees one opaque result instead of shift/or chains built from every inlined multiply.
P = 'Duke9500/fixedPoint_math.h'
s = open(P, encoding='latin-1', newline='').read()

old = {
'mul': ('#define DEFFUN(N) \\\r\n'
        'static __inline int32_t mulscale##N(int32_t input1, int32_t input2) \\\r\n'
        '{ return mulscale(input1,input2,N); }\r\n'),
'dmul': ('#define DEFFUN(N) \\\r\n'
         'static __inline int32_t dmulscale##N(int32_t input1, int32_t input2,int32_t input3,int32_t input4) \\\r\n'
         '{ return dmulscale(input1,input2,input3,input4,N); }\r\n'),
'tmul': ('#define DEFFUN(N) \\\r\n'
         'static __inline int32_t tmulscale##N(int32_t i1, int32_t i2,int32_t i3,int32_t i4,int32_t i5,int32_t i6) \\\r\n'
         '{ return tmulscale(i1,i2,i3,i4,i5,i6,N); }\r\n'),
}
new = {
'mul': ('#define DEFFUN(N) \\\r\n'
        'static __inline int32_t mulscale##N(int32_t input1, int32_t input2) \\\r\n'
        '{ uint32_t lo; int32_t hi; \\\r\n'
        '  __asm__ ("smull %0, %1, %2, %3\\n\\tmov %0, %0, lsr %4\\n\\torr %0, %0, %1, lsl %5" : "=&r" (lo), "=&r" (hi) \\\r\n'
        '    : "r" (input1), "r" (input2), "i" (N), "i" (32-(N))); \\\r\n'
        '  return (int32_t)lo; }\r\n'),
'dmul': ('#define DEFFUN(N) \\\r\n'
         'static __inline int32_t dmulscale##N(int32_t input1, int32_t input2,int32_t input3,int32_t input4) \\\r\n'
         '{ uint32_t lo; int32_t hi; \\\r\n'
         '  __asm__ ("smull %0, %1, %2, %3\\n\\tsmlal %0, %1, %4, %5\\n\\tmov %0, %0, lsr %6\\n\\torr %0, %0, %1, lsl %7" : "=&r" (lo), "=&r" (hi) \\\r\n'
         '    : "r" (input1), "r" (input2), "r" (input3), "r" (input4), "i" (N), "i" (32-(N))); \\\r\n'
         '  return (int32_t)lo; }\r\n'),
'tmul': ('#define DEFFUN(N) \\\r\n'
         'static __inline int32_t tmulscale##N(int32_t i1, int32_t i2,int32_t i3,int32_t i4,int32_t i5,int32_t i6) \\\r\n'
         '{ uint32_t lo; int32_t hi; \\\r\n'
         '  __asm__ ("smull %0, %1, %2, %3\\n\\tsmlal %0, %1, %4, %5\\n\\tsmlal %0, %1, %6, %7\\n\\tmov %0, %0, lsr %8\\n\\torr %0, %0, %1, lsl %9" : "=&r" (lo), "=&r" (hi) \\\r\n'
         '    : "r" (i1), "r" (i2), "r" (i3), "r" (i4), "r" (i5), "r" (i6), "i" (N), "i" (32-(N))); \\\r\n'
         '  return (int32_t)lo; }\r\n'),
}
note = ('/* Duke9500: on the phone the shift is inside the asm. Built from scale64to32, the or of two\r\n'
        '   shifts from every inlined multiply overflowed cc1\'s stack. N is 1..32: lsr #32 gives 0 and\r\n'
        '   lsl #0 leaves hi, so 32 needs no special case. */\r\n')
first = True
for k in ('mul', 'dmul', 'tmul'):
    assert s.count(old[k]) == 1, k
    head = note if first else ''
    first = False
    s = s.replace(old[k], head + '#if defined(__MARM__) && !defined(DUKE9500_HOSTCHECK)\r\n' + new[k]
                  + '#else\r\n' + old[k] + '#endif\r\n')
open(P, 'w', encoding='latin-1', newline='').write(s)
print('ok')
