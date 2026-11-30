# port6.py - one-off: ARM multiplies for the Build engine's fixed-point helpers, a faster 64-bit
# divide for its scale/divscale, static buffers for the big stack frames. Run from Duke9500\Duke9500.
def rd(f): return open(f, encoding='latin-1', newline='').read()
def wr(f, s): open(f, 'w', encoding='latin-1', newline='').write(s)

def rep(f, a, b, count=1):
    s = rd(f)
    if a not in s:
        a, b = a.replace('\n', '\r\n'), b.replace('\n', '\r\n')
    if a not in s:
        raise SystemExit(f + ': not found: ' + a)
    wr(f, s.replace(a, b, count))

# --- multiplies: smull/smlal instead of GCC's long long multiply
rep('fixedPoint_math.h',
'''static inline int mulscale (int32_t input1, int32_t input2, int32_t input3)
{
	return (int)(mul32_64(input1,input2)>>input3);
}
static inline int dmulscale  (int32_t input1, int32_t input2, int32_t input3,int32_t input4,int32_t input5)
{
	return (int)((mul32_64(input1,input2) + mul32_64(input3,input4))>>input5);
}
static inline int tmulscale(int32_t i1, int32_t i2, int32_t i3, int32_t i4, int32_t i5, int32_t i6,int32_t shift)
{
	return (int)((mul32_64(i1,i2) + mul32_64(i3,i4) + mul32_64(i5,i6))>>shift);
}
''',
'''#if defined(__MARM__) && !defined(DUKE9500_HOSTCHECK)
/* Duke9500: these run for every wall, sprite and clip test. The product's two words go
   straight from smull/smlal to the shift; n is a constant once inlined, so the tests
   for 0 and 32 (shifts C does not define) fold away. */
static __inline int32_t scale64to32(uint32_t lo, int32_t hi, int n)
{
	if (n == 0) return (int32_t)lo;
	if (n == 32) return hi;
	return (int32_t)((lo >> n) | ((uint32_t)hi << (32 - n)));
}
static inline int mulscale (int32_t input1, int32_t input2, int32_t input3)
{
	uint32_t lo; int32_t hi;
	__asm__ ("smull %0, %1, %2, %3" : "=&r" (lo), "=&r" (hi) : "r" (input1), "r" (input2));
	return scale64to32(lo, hi, input3);
}
static inline int dmulscale  (int32_t input1, int32_t input2, int32_t input3,int32_t input4,int32_t input5)
{
	uint32_t lo; int32_t hi;
	__asm__ ("smull %0, %1, %2, %3\\n\\tsmlal %0, %1, %4, %5" : "=&r" (lo), "=&r" (hi)
		: "r" (input1), "r" (input2), "r" (input3), "r" (input4));
	return scale64to32(lo, hi, input5);
}
static inline int tmulscale(int32_t i1, int32_t i2, int32_t i3, int32_t i4, int32_t i5, int32_t i6,int32_t shift)
{
	uint32_t lo; int32_t hi;
	__asm__ ("smull %0, %1, %2, %3\\n\\tsmlal %0, %1, %4, %5\\n\\tsmlal %0, %1, %6, %7" : "=&r" (lo), "=&r" (hi)
		: "r" (i1), "r" (i2), "r" (i3), "r" (i4), "r" (i5), "r" (i6));
	return scale64to32(lo, hi, shift);
}
#else
static inline int mulscale (int32_t input1, int32_t input2, int32_t input3)
{
	return (int)(mul32_64(input1,input2)>>input3);
}
static inline int dmulscale  (int32_t input1, int32_t input2, int32_t input3,int32_t input4,int32_t input5)
{
	return (int)((mul32_64(input1,input2) + mul32_64(input3,input4))>>input5);
}
static inline int tmulscale(int32_t i1, int32_t i2, int32_t i3, int32_t i4, int32_t i5, int32_t i6,int32_t shift)
{
	return (int)((mul32_64(i1,i2) + mul32_64(i3,i4) + mul32_64(i5,i6))>>shift);
}
#endif
''')

# --- 64-bit divide: scale() and divscale() land here; start at the dividend's top bit, and
# keep the remainder in one word when the divisor fits one (it nearly always does)
rep('armrt.c',
'''    unsigned rl = 0, rh = 0, Ql = 0, Qh = 0;
    int i;
    for (i = 63; i >= 0; i--) {
''',
'''    unsigned rl = 0, rh = 0, Ql = 0, Qh = 0;
    int i;
    /* Duke9500: leading zero bits of the dividend need no work */
    i = 63;
    if (!nh) i = 31;
    while (i > 0 && !((i >= 32 ? nh >> (i - 32) : nl >> i) & 1)) i--;
    if (!dh && !(dl >> 31)) {
        /* divisor below 2^31: the remainder stays below it, so one word holds it */
        unsigned r = 0;
        for (; i >= 32; i--) {
            r = (r << 1) | ((nh >> (i - 32)) & 1);
            if (r >= dl) { r -= dl; Qh |= 1u << (i - 32); }
        }
        for (; i >= 0; i--) {
            r = (r << 1) | ((nl >> i) & 1);
            if (r >= dl) { r -= dl; Ql |= 1u << i; }
        }
        *ql = Ql; *qh = Qh; *rl_out = r; *rh_out = 0;
        return;
    }
    for (; i >= 0; i--) {
''')

# --- big frames: 20 KB save-game script buffers and the 8 KB tmb buffer
s = rd('menues.c')
for a, b in (('    char  *fnptr, scriptptrs[MAXSCRIPTSIZE];', '    char  *fnptr;\n    static char scriptptrs[MAXSCRIPTSIZE];'),
             ('    char  *fnptr,scriptptrs[MAXSCRIPTSIZE];', '    char  *fnptr;\n    static char scriptptrs[MAXSCRIPTSIZE];')):
    if a not in s:
        raise SystemExit('menues.c: not found: ' + a)
    s = s.replace(a, b)
wr('menues.c', s)
rep('game.c', '    uint8_t  tmb[8000];', '    static uint8_t  tmb[8000];')
