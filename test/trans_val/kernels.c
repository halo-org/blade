#include <stdint.h>
#include <stddef.h>
typedef uint64_t U;
typedef unsigned char Byte;
#define K(name) __attribute__((section("fn_" #name), noipa)) \
    U name(U a, U b, U c, Byte *p)

typedef struct __attribute__((may_alias)) {
    U id, length;
    Byte tag, reserved[7];
} Record;
_Static_assert(sizeof(Record) == 24 && offsetof(Record, tag) == 16, "record layout");

K(record) {
    volatile Record *r = (Record *)p;
    U n = r->length + a;
    r->tag = b;
    r->length = n;
    return n;
}
K(record_at) {
    volatile Record *r = (Record *)p + a;
    U n = r->id ^ b;
    r->length = n;
    return n;
}
K(copy8) {
    do { --a; p[a] = ((Byte *)b)[a]; } while (a);
    return c;
}
K(exchange) {
    volatile Byte *q = p;
    U x = q[a], y = q[b];
    q[a] = y;
    q[b] = x;
    return x;
}
K(scan) {
    do { if (p[--a] == b) return a; } while (a);
    return c;
}
K(partition) {
    volatile Byte *q = p;
    do {
        U x = q[--a];
        if (x >= b) {
            U y = q[--c];
            q[a] = y;
            q[c] = x;
        }
    } while (a);
    return c;
}
K(search) {
    do {
        U m = (a+b) >> 1;
        if (p[m] < c) a = m+1;
        else b = m;
    } while (a < b);
    return a;
}
K(step_sum) {
    U i = 0;
    do { b += p[i]; ++i; } while (i != a);
    return b;
}
K(step_xor) {
    U i = 0;
    do { b ^= p[i]; ++i; } while (i != a);
    return b;
}
K(nested) {
    do {
        U i = c+1;
        do { b = b*9 + a; } while (--i);
        --a;
    } while (a);
    return b;
}
K(matrix) {
    do {
        U i = c+1;
        do { b = (b ^ p[--i])*5; } while (i);
    } while (--a);
    return b;
}
K(twoloops) {
    do { b = (b*5) ^ c; } while (--a);
    do { b = (b*9) ^ c; } while (--c);
    return b;
}
K(fold) {
    for (U i = 0; i < 8; ++i) b += a*3;
    return b;
}
K(fold2) {
    for (U i = 0; i != 8; ++i) b += 11*i;
    return b;
}
K(scaled) { do { b += a*24 + c; b ^= a; } while (--a); return b; }
K(spill) { volatile U x=b; do { x ^= p[--a]; } while (a); return x; }
K(slots) {
    volatile U x=b, y=c;
    do { x += a; y ^= a; } while (--a);
    return x+y;
}
K(callee) { p[1] = b; return c-a; }
K(outer) { return callee(a,b,c,p) + b; }
K(twice) { U t=callee(a,b,c,p); return t + callee(b,a,c,p); }
K(calls) {
    do { b = callee(a,b,c,p); } while (--a);
    return b;
}
K(held) {
    volatile U x=b^c;
    U t=callee(a,b,c,p);
    return x+t;
}

#define R(x,k) ((x >> (k)) | (x << (32-(k))))
typedef uint32_t Word32 __attribute__((may_alias));
K(round256) {
    volatile Word32 *q = (Word32 *)p;
    uint32_t x=q[0], y=q[1], z=q[2], d=q[3], e=q[4], f=q[5], g=q[6], h=q[7];
    uint32_t s1=R(e,6)^R(e,11)^R(e,25), ch=(e&f)^(~e&g);
    uint32_t s0=R(x,2)^R(x,13)^R(x,22), maj=(x&y)^(x&z)^(y&z);
    uint32_t t=h+s1+ch+(uint32_t)a+(uint32_t)b;
    q[7]=g; q[6]=f; q[5]=e; q[4]=d+t;
    q[3]=z; q[2]=y; q[1]=x; q[0]=t+s0+maj;
    return c;
}

K(lexer) {
    do {
        U digit = (U)p[--a] - '0';
        if (digit > 9) break;
        b = b*10 + digit;
    } while (a);
    return b;
}
