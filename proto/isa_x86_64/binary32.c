#include "x86.h"

/* SSE binary32, masked exceptions, no DAZ or FTZ, round to nearest even.
   Only integers are used here. Sticky shifts preserve inexactness even when
   the exponent difference exceeds the width of a machine word. */
enum { INVALID_FP = 1, DENORMAL = 2, OVERFLOW = 8, UNDERFLOW = 16, INEXACT = 32 };
enum { HIDDEN = 0x800000, QUIET = 0x400000, INF = 0x7f800000 };
#define SIGN UINT32_C(0x80000000)

static uint64_t sticky(uint64_t x, unsigned n)
{
    if (n >= 64) return x != 0;
    return (x >> n) | ((x & ((UINT64_C(1) << n) - 1)) != 0);
}

static uint32_t round_pack(uint32_t sign, int e, uint64_t m, uint32_t *csr)
{
    /* Normalize to bit 26, reserving guard, round and sticky bits. */
    while (m >= 16 * HIDDEN) { m = sticky(m, 1); ++e; }
    while (m < 8 * HIDDEN) { m <<= 1; --e; }
    /* Tininess is tested after rounding at full precision, before the
       exponent is clamped for subnormal storage. */
    int tiny = e < 0 || (!e && m < 16 * HIDDEN - 4);
    if (e <= 0) {
        m = sticky(m, 1 - e);
        e = 1;
    }
    unsigned frac = m & 7;
    m = (m >> 3) + (frac > 4 || (frac == 4 && (m & 8)));
    if (m == 2 * HIDDEN) { m >>= 1; ++e; }
    if (e >= 255) {
        *csr |= OVERFLOW | INEXACT;
        return sign | INF;
    }
    if (frac) *csr |= INEXACT | (tiny ? UNDERFLOW : 0);
    return sign | ((uint32_t)(e - 1) * HIDDEN + (uint32_t)m);
}

uint32_t binary32(uint32_t a, uint32_t b, int multiply, uint32_t *csr)
{
    uint32_t x = a & ~SIGN, y = b & ~SIGN;
    if (x > INF || y > INF) {
        if ((x > INF && !(x & QUIET)) || (y > INF && !(y & QUIET)))
            *csr |= INVALID_FP;
        return (x > INF ? a : b) | QUIET;
    }
    if (x < y) return binary32(b, a, multiply, csr);
    uint32_t sign = (multiply ? a ^ b : a) & SIGN;
    int same = !((a ^ b) & SIGN);
    if ((x && x < HIDDEN) || (y && y < HIDDEN)) *csr |= DENORMAL;
    if (x == INF) {
        if (multiply ? !y : (y == INF && !same)) {
            *csr |= INVALID_FP;
            return SIGN | INF | QUIET;
        }
        return sign | INF;
    }
    if (multiply && !y) return sign;
    if (!multiply && x == y && !same) return 0;
    if (!y) return a;

    int ex = x >> 23, ey = y >> 23;
    uint64_t mx = (x % HIDDEN) + (ex ? HIDDEN : 0);
    uint64_t my = (y % HIDDEN) + (ey ? HIDDEN : 0);
    if (!ex) ex = 1;
    if (!ey) ey = 1;
    if (multiply)
        return round_pack(sign, ex + ey - 127 - 20, mx * my, csr);
    mx <<= 3;
    my = sticky(my << 3, ex - ey);
    return round_pack(sign, ex, same ? mx + my : mx - my, csr);
}
