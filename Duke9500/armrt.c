/* armrt.c - ARM (device) build only.

   This SDK's egcc.lib does not provide GCC's 64-bit divide/modulo helpers.
   Provide them here, written with 32-bit operations only so they cannot
   recurse into themselves. Slow (bitwise), but the hot path (FixedDiv) no longer
   uses them; this is a safety net for any other 64-bit division.
   The WINS build has its own equivalents in winsrt.c. */

#ifndef _MSC_VER

typedef union {
    long long ll;
    struct { unsigned lo, hi; } w;   /* little-endian ARM: low word first */
} ll_t;

static void udiv64(unsigned nl, unsigned nh, unsigned dl, unsigned dh,
                   unsigned *ql, unsigned *qh, unsigned *rl_out, unsigned *rh_out)
{
    unsigned rl = 0, rh = 0, Ql = 0, Qh = 0;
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
        unsigned carry = rh >> 31;
        unsigned bit = (i >= 32) ? ((nh >> (i - 32)) & 1) : ((nl >> i) & 1);
        rh = (rh << 1) | (rl >> 31);
        rl = (rl << 1) | bit;
        if (carry || rh > dh || (rh == dh && rl >= dl)) {
            unsigned t = rl;
            rl -= dl;
            rh -= dh + (t < dl);
            if (i >= 32) Qh |= 1u << (i - 32); else Ql |= 1u << i;
        }
    }
    *ql = Ql; *qh = Qh; *rl_out = rl; *rh_out = rh;
}

static void neg64(unsigned *lo, unsigned *hi)
{
    *lo = ~*lo + 1;
    *hi = ~*hi + (*lo == 0);
}

unsigned long long __udivdi3(unsigned long long a, unsigned long long b)
{
    ll_t x, y, q;
    unsigned rl, rh;
    x.ll = (long long)a; y.ll = (long long)b;
    udiv64(x.w.lo, x.w.hi, y.w.lo, y.w.hi, &q.w.lo, &q.w.hi, &rl, &rh);
    return (unsigned long long)q.ll;
}

unsigned long long __umoddi3(unsigned long long a, unsigned long long b)
{
    ll_t x, y, q, r;
    x.ll = (long long)a; y.ll = (long long)b;
    udiv64(x.w.lo, x.w.hi, y.w.lo, y.w.hi, &q.w.lo, &q.w.hi, &r.w.lo, &r.w.hi);
    return (unsigned long long)r.ll;
}

long long __divdi3(long long a, long long b)
{
    ll_t x, y, q;
    unsigned rl, rh;
    int neg = 0;
    x.ll = a; y.ll = b;
    if ((int)x.w.hi < 0) { neg ^= 1; neg64(&x.w.lo, &x.w.hi); }
    if ((int)y.w.hi < 0) { neg ^= 1; neg64(&y.w.lo, &y.w.hi); }
    udiv64(x.w.lo, x.w.hi, y.w.lo, y.w.hi, &q.w.lo, &q.w.hi, &rl, &rh);
    if (neg) neg64(&q.w.lo, &q.w.hi);
    return q.ll;
}

long long __moddi3(long long a, long long b)
{
    ll_t x, y, q, r;
    int neg = 0;
    x.ll = a; y.ll = b;
    if ((int)x.w.hi < 0) { neg = 1; neg64(&x.w.lo, &x.w.hi); }   /* remainder takes the sign of the dividend */
    if ((int)y.w.hi < 0) { neg64(&y.w.lo, &y.w.hi); }
    udiv64(x.w.lo, x.w.hi, y.w.lo, y.w.hi, &q.w.lo, &q.w.hi, &r.w.lo, &r.w.hi);
    if (neg) neg64(&r.w.lo, &r.w.hi);
    return r.ll;
}

/* ---- comparisons: return 0 if a<b, 1 if a==b, 2 if a>b (libgcc convention) ---- */

int __ucmpdi2(unsigned long long a, unsigned long long b)
{
    ll_t x, y;
    x.ll = (long long)a; y.ll = (long long)b;
    if (x.w.hi != y.w.hi) return (x.w.hi < y.w.hi) ? 0 : 2;
    if (x.w.lo != y.w.lo) return (x.w.lo < y.w.lo) ? 0 : 2;
    return 1;
}

int __cmpdi2(long long a, long long b)
{
    ll_t x, y;
    x.ll = a; y.ll = b;
    if (x.w.hi != y.w.hi) return ((int)x.w.hi < (int)y.w.hi) ? 0 : 2;
    if (x.w.lo != y.w.lo) return (x.w.lo < y.w.lo) ? 0 : 2;
    return 1;
}

/* ---- negate ---- */

long long __negdi2(long long a)
{
    ll_t x;
    x.ll = a;
    neg64(&x.w.lo, &x.w.hi);
    return x.ll;
}

/* ---- shifts ---- */

long long __ashldi3(long long a, int n)
{
    ll_t x;
    x.ll = a;
    if (n <= 0) return a;
    if (n >= 64) { x.w.lo = 0; x.w.hi = 0; }
    else if (n >= 32) { x.w.hi = x.w.lo << (n - 32); x.w.lo = 0; }
    else { x.w.hi = (x.w.hi << n) | (x.w.lo >> (32 - n)); x.w.lo <<= n; }
    return x.ll;
}

long long __lshrdi3(long long a, int n)
{
    ll_t x;
    x.ll = a;
    if (n <= 0) return a;
    if (n >= 64) { x.w.lo = 0; x.w.hi = 0; }
    else if (n >= 32) { x.w.lo = x.w.hi >> (n - 32); x.w.hi = 0; }
    else { x.w.lo = (x.w.lo >> n) | (x.w.hi << (32 - n)); x.w.hi >>= n; }
    return x.ll;
}

long long __ashrdi3(long long a, int n)
{
    ll_t x;
    int sign;
    x.ll = a;
    if (n <= 0) return a;
    sign = (int)x.w.hi >> 31;                       /* 0 or -1 */
    if (n >= 64) { x.w.lo = (unsigned)sign; x.w.hi = (unsigned)sign; }
    else if (n >= 32) { x.w.lo = (unsigned)((int)x.w.hi >> (n - 32)); x.w.hi = (unsigned)sign; }
    else { x.w.lo = (x.w.lo >> n) | (x.w.hi << (32 - n)); x.w.hi = (unsigned)((int)x.w.hi >> n); }
    return x.ll;
}

/* ---- multiply (32x32->64 built from 16-bit halves so it cannot recurse) ---- */

static void umul32(unsigned a, unsigned b, unsigned *lo, unsigned *hi)
{
    unsigned al = a & 0xffff, ah = a >> 16, bl = b & 0xffff, bh = b >> 16;
    unsigned ll = al * bl, lh = al * bh, hl = ah * bl, hh = ah * bh;
    unsigned mid = (ll >> 16) + (lh & 0xffff) + (hl & 0xffff);
    *lo = (ll & 0xffff) | (mid << 16);
    *hi = hh + (lh >> 16) + (hl >> 16) + (mid >> 16);
}

long long __muldi3(long long a, long long b)
{
    ll_t x, y, r;
    x.ll = a; y.ll = b;
    umul32(x.w.lo, y.w.lo, &r.w.lo, &r.w.hi);
    r.w.hi += x.w.lo * y.w.hi + x.w.hi * y.w.lo;
    return r.ll;
}

#endif /* !_MSC_VER */
