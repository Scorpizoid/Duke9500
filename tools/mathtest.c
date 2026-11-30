/* mathtest.c - host test for Duke9500's arithmetic. Checks armrt.c's udiv64 and the word-joining
   of fixedPoint_math.h's scale64to32 against the PC's native 64-bit results. The smull/smlal
   strings themselves only run on the phone.

   gcc -O1 -I..\Duke9500 mathtest.c -o mathtest.exe && mathtest */

#include <stdio.h>
#include <stdint.h>

/* the helpers armrt.c defines would replace libgcc's here, so only udiv64 is taken from it */
#define __udivdi3 x__udivdi3
#define __umoddi3 x__umoddi3
#define __divdi3 x__divdi3
#define __moddi3 x__moddi3
#define __ucmpdi2 x__ucmpdi2
#define __cmpdi2 x__cmpdi2
#define __negdi2 x__negdi2
#define __ashldi3 x__ashldi3
#define __ashrdi3 x__ashrdi3
#define __lshrdi3 x__lshrdi3
#define __muldi3 x__muldi3
#include "armrt.c"

static int32_t scale64to32(uint32_t lo, int32_t hi, int n)
{
    if (n == 0) return (int32_t)lo;
    if (n == 32) return hi;
    return (int32_t)((lo >> n) | ((uint32_t)hi << (32 - n)));
}

static uint64_t rng_state = 0x9E3779B97F4A7C15ULL;
static uint64_t rng(void)
{
    uint64_t x = rng_state;
    x ^= x << 13; x ^= x >> 7; x ^= x << 17;
    return rng_state = x;
}

/* random width, so small, large and top-bit values all occur */
static uint64_t val(void)
{
    int bits = (int)(rng() % 65);
    uint64_t v = rng();
    return bits == 0 ? 0 : v >> (64 - bits);
}

int main(void)
{
    long i, bad = 0, n = 5000000;

    for (i = 0; i < n; i++)
    {
        uint64_t a = val(), b = val();
        unsigned ql, qh, rl, rh;
        uint64_t q, r;
        if (!b) b = 1;
        udiv64((unsigned)a, (unsigned)(a >> 32), (unsigned)b, (unsigned)(b >> 32), &ql, &qh, &rl, &rh);
        q = ((uint64_t)qh << 32) | ql;
        r = ((uint64_t)rh << 32) | rl;
        if (q != a / b || r != a % b)
        {
            if (bad++ < 10)
                printf("udiv64 %llx / %llx: got %llx r %llx\n", (unsigned long long)a,
                       (unsigned long long)b, (unsigned long long)q, (unsigned long long)r);
        }
    }
    printf("udiv64: %ld cases, %ld bad\n", n, bad);

    bad = 0;
    for (i = 0; i < n; i++)
    {
        int64_t p = (int64_t)val();
        int s = (int)(rng() % 33);
        int32_t want = (int32_t)(p >> s);
        int32_t got = scale64to32((uint32_t)p, (int32_t)(p >> 32), s);
        if (want != got)
        {
            if (bad++ < 10)
                printf("scale %llx >> %d: got %x want %x\n", (unsigned long long)p, s, got, want);
        }
    }
    printf("scale64to32: %ld cases, %ld bad\n", n, bad);
    return 0;
}
