# port17.py - one-off: the crash dropping down the E1L1 shaft. GCC 2.9 gave the macros' high word,
# unused once the asm ends, the register holding a live value: "globvis = mulscale4(...)" lost
# &globvis to it and wrote through the high word. The high word is now ip, declared clobbered.
P = 'Duke9500/fixedPoint_math.h'
s = open(P, encoding='latin-1', newline='').read()
BS = chr(92)
NL = BS + 'n'
T = NL + BS + 't'

old_new = (
    # mulscale
    ('{ uint32_t lo; int32_t hi; ' + BS + '\r\n'
     '  __asm__ ("smull %0, %1, %2, %3' + T + 'mov %0, %0, lsr %4' + T + 'orr %0, %0, %1, lsl %5" : "=&r" (lo), "=&r" (hi) ' + BS + '\r\n'
     '    : "r" (input1), "r" (input2), "i" (N), "i" (32-(N))); ' + BS + '\r\n',
     '{ uint32_t lo; ' + BS + '\r\n'
     '  __asm__ ("smull %0, ip, %1, %2' + T + 'mov %0, %0, lsr %3' + T + 'orr %0, %0, ip, lsl %4" : "=&r" (lo) ' + BS + '\r\n'
     '    : "r" (input1), "r" (input2), "i" (N), "i" (32-(N)) : "ip"); ' + BS + '\r\n'),
    # dmulscale
    ('{ uint32_t lo; int32_t hi; ' + BS + '\r\n'
     '  __asm__ ("smull %0, %1, %2, %3' + T + 'smlal %0, %1, %4, %5' + T + 'mov %0, %0, lsr %6' + T + 'orr %0, %0, %1, lsl %7" : "=&r" (lo), "=&r" (hi) ' + BS + '\r\n'
     '    : "r" (input1), "r" (input2), "r" (input3), "r" (input4), "i" (N), "i" (32-(N))); ' + BS + '\r\n',
     '{ uint32_t lo; ' + BS + '\r\n'
     '  __asm__ ("smull %0, ip, %1, %2' + T + 'smlal %0, ip, %3, %4' + T + 'mov %0, %0, lsr %5' + T + 'orr %0, %0, ip, lsl %6" : "=&r" (lo) ' + BS + '\r\n'
     '    : "r" (input1), "r" (input2), "r" (input3), "r" (input4), "i" (N), "i" (32-(N)) : "ip"); ' + BS + '\r\n'),
    # tmulscale
    ('{ uint32_t lo; int32_t hi; ' + BS + '\r\n'
     '  __asm__ ("smull %0, %1, %2, %3' + T + 'smlal %0, %1, %4, %5' + T + 'smlal %0, %1, %6, %7' + T + 'mov %0, %0, lsr %8' + T + 'orr %0, %0, %1, lsl %9" : "=&r" (lo), "=&r" (hi) ' + BS + '\r\n'
     '    : "r" (i1), "r" (i2), "r" (i3), "r" (i4), "r" (i5), "r" (i6), "i" (N), "i" (32-(N))); ' + BS + '\r\n',
     '{ uint32_t lo; ' + BS + '\r\n'
     '  __asm__ ("smull %0, ip, %1, %2' + T + 'smlal %0, ip, %3, %4' + T + 'smlal %0, ip, %5, %6' + T + 'mov %0, %0, lsr %7' + T + 'orr %0, %0, ip, lsl %8" : "=&r" (lo) ' + BS + '\r\n'
     '    : "r" (i1), "r" (i2), "r" (i3), "r" (i4), "r" (i5), "r" (i6), "i" (N), "i" (32-(N)) : "ip"); ' + BS + '\r\n'),
)
for old, new in old_new:
    assert s.count(old) == 1, old[:80]
    s = s.replace(old, new)

old = ('/* Duke9500: on the phone the shift is inside the asm. Built from scale64to32, the or of two\r\n'
       '   shifts from every inlined multiply overflowed cc1\'s stack. N is 1..32: lsr #32 gives 0 and\r\n'
       '   lsl #0 leaves hi, so 32 needs no special case. */\r\n')
new = ('/* Duke9500: on the phone the shift is inside the asm. Built from scale64to32, the or of two\r\n'
       '   shifts from every inlined multiply overflowed cc1\'s stack. N is 1..32: lsr #32 gives 0 and\r\n'
       '   lsl #0 leaves the high word, so 32 needs no special case. The high word goes in ip, not an\r\n'
       '   output: GCC 2.9 gave an output unused after the asm a register that held a live value. */\r\n')
assert s.count(old) == 1
s = s.replace(old, new)
open(P, 'w', encoding='latin-1', newline='').write(s)
print('ok')
