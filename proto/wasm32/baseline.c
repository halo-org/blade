// Freestanding size comparison: same public entry points and input layout.
typedef unsigned u32;
typedef unsigned char byte;
#include "tables.h"

u32 fib(u32 n) {
    return n < 2 ? n : fib(n - 1) + fib(n - 2);
}

u32 strlen(const byte *p) {
    u32 n = 0;
    while (p[n]) ++n;
    return n;
}

void qsort(int *p, int n) {
    if (n < 2) return;
    int i = 0, j = n - 1, pivot = p[n / 2];
    while (i <= j) {
        while (p[i] < pivot) ++i;
        while (p[j] > pivot) --j;
        if (i <= j) {
            int t = p[i];
            p[i++] = p[j];
            p[j--] = t;
        }
    }
    if (j > 0) qsort(p, j + 1);
    if (i < n) qsort(p + i, n - i);
}

static u32 r(u32 x, u32 k) { return __builtin_rotateright32(x, k); }
static void put(byte *p, u32 x) {
    x = __builtin_bswap32(x);
    __builtin_memcpy(p, &x, 4);
}

void sha256(byte *msg, u32 len, u32 *out) {
    u32 size = (len + 72) & ~63u;
    msg[len] = 128;
    for (u32 i = len + 1; i < size - 8; ++i) msg[i] = 0;
    put(msg + size - 8, len >> 29);
    put(msg + size - 4, len << 3);
    for (u32 i = 0; i < 8; ++i) out[i] = IV[i];
    for (u32 block = 0; block < size; block += 64) {
        u32 w[64];
        for (u32 i = 0; i < 16; ++i) {
            u32 x;
            __builtin_memcpy(&x, msg + block + 4*i, 4);
            w[i] = __builtin_bswap32(x);
        }
        for (u32 i = 16; i < 64; ++i) {
            u32 x = w[i-15], y = w[i-2];
            w[i] = w[i-16] + (r(x,7) ^ r(x,18) ^ (x >> 3))
                 + w[i-7] + (r(y,17) ^ r(y,19) ^ (y >> 10));
        }
        u32 a = out[0], b = out[1], c = out[2], d = out[3];
        u32 e = out[4], f = out[5], g = out[6], h = out[7];
        for (u32 i = 0; i < 64; ++i) {
            u32 t = h + (r(e,6) ^ r(e,11) ^ r(e,25)) + (g ^ (e & (f ^ g))) + K[i] + w[i];
            u32 u = (r(a,2) ^ r(a,13) ^ r(a,22)) + ((a & b) | ((a ^ b) & c));
            h = g; g = f; f = e; e = d + t;
            d = c; c = b; b = a; a = t + u;
        }
        out[0] += a; out[1] += b; out[2] += c; out[3] += d;
        out[4] += e; out[5] += f; out[6] += g; out[7] += h;
    }
    for (u32 i = 0; i < 8; ++i) out[i] = __builtin_bswap32(out[i]);
}
