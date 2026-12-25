/* Compile independently at -O2. Linux linker section boundaries give
 * the tests raw relocated code, not a compiler-supplied disassembly. */
#include <stdint.h>
typedef uint64_t U;
#define K(name) __attribute__((section("fn_" #name), noipa)) \
    U name(U a, U b, U c, U *p)

K(fold)    { return a + (4 + 12 * 2); }
K(scale)   { return a*5 + b; }
K(shl)     { return a*32; }
K(combine) { return a*24; }
K(shr)     { return a >> 13; }
K(bitmix)  { return (a ^ b) & c; }
K(diff)    { return a - b; }
K(madd)    { return a*b + c; }
K(submix)  { return (a+b) ^ (b-c); }
K(branch)  { if (a < b) return a*b; return a+b; }
K(equal)   { if (a == b) return a*3; return c+21; }
K(sign)    { if ((int64_t)a < 0) return c >> 2; return b + a; }
K(choose)  { if (a >= b) return c-a; return b*c; }
K(flip)    { if (a < b) return p[b]; return p[a]; }
K(load)    { return p[a+2]; }
K(store)   { p[a] = b; return c; }
K(update)  { U z = p[a] + b; p[a] = z; return z; }
K(recur)   { do { b = b*9 + c; } while (--a); return b; }
K(spill)   { volatile U s = b; do { s += c; } while (--a); return s; }
K(sum)     { do { b += p[--a]; } while (a); return b; }
K(walk)    { volatile U s = b; do { s ^= p[--a]; } while (a); return s; }
K(callee)  { p[1] = b; return c - a; }
K(inner)   { return callee(a,b,c,p) + 1; }
K(outer)   { return callee(a,b,c,p) + b; }
K(twice)   { U t = callee(a,b,c,p); return t + callee(b,a,c,p); }
