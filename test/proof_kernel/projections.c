/* Independent cases for the byte extents and direct projection rules.
   Query is the little-endian x86-64 wire record consumed by query.blade.
   No compiler declarations or generated certificates are inputs here. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

typedef uint64_t Word;
typedef struct { Word root, storage, limit, lo, hi; } Extent;
typedef struct { uint8_t op, type; uint16_t aux; uint32_t a, b; } Inst;
typedef struct { uint32_t kind, site, path, a, b; } Claim;
typedef struct {
    Extent extents[2];
    Inst code[7];
    Claim claims[2];
    uint32_t mode, id, count;
    Word cert[4];
} Query;
_Static_assert(sizeof(Query) == 248, "unexpected query layout");
enum { BLOCK=23, LITERAL=2, U64=5, DIRECT=9, ACCUMULATOR=18, RESIDUAL, BIT_BOUND };
enum { ADD=3, SUB, SHL=8, SHR, AND, OR, XOR };
#define LENGTH(a) (sizeof(a)/sizeof((a)[0]))
static FILE *input, *output;
static unsigned counts[2][2], forged;

static void emit(const Query *q, int expected) {
    if (fwrite(q, sizeof *q, 1, input) != 1 || fputc(expected, output) == EOF) exit(2);
    ++counts[q->mode][expected];
}

static int valid(Extent x) {
    return x.root && x.storage && x.storage < 4 && x.hi <= x.limit && x.lo <= x.hi;
}

static int separate(Extent a, Extent b) {
    if (!valid(a) || !valid(b)) return 0;
    /* Distinct argument roots can still alias. Within a root the storage
       description must agree, and one interval must end before the other. */
    if (a.root != b.root) return !(a.storage == 2 && b.storage == 2);
    if (a.limit != b.limit || a.storage != b.storage) return 0;
    return !(a.hi > b.lo && b.hi > a.lo);
}

static void extents(void) {
    Extent rows[128];
    size_t n = 0;
    for (Word storage = 1; storage <= 3; ++storage)
        for (Word root = 1; root <= 2; ++root)
            for (Word lo = 0; lo <= 4; ++lo)
                for (Word hi = lo; hi <= 4; ++hi)
                    rows[n++] = (Extent){root,storage,4,lo,hi};
    const Extent edges[] = {
        {1,1,3,0,2}, {1,1,5,3,5}, {0,1,4,2,4}, {1,0,4,2,4}, {1,4,4,2,4},
        {1,2,4,3,2}, {1,2,4,3,5}, {1,3,0,0,0}, {1,3,0,0,1},
        {UINT64_MAX,1,UINT64_MAX,0,UINT64_MAX-1},
        {UINT64_MAX,1,UINT64_MAX,UINT64_MAX-1,UINT64_MAX}
    };
    for (size_t i = 0; i < LENGTH(edges); ++i) rows[n++] = edges[i];
    for (size_t i = 0; i < n; ++i) for (size_t j = 0; j < n; ++j) {
        Query q = {.extents={rows[i],rows[j]}};
        emit(&q, separate(rows[i],rows[j]));
    }
}

/* Evaluate the sufficient bound, not just a sample of concrete operands.
   Detect carry independently of the kernel's subtraction-based checks. */
static int bound(unsigned op, Word a, Word b, Word upper, Word width) {
    if (width != 8 && width != 16 && width != 32 && width != 64) return 0;
    if (width < 64 && ((a | upper) >> width)) return 0;
    switch (op) {
    case AND: return (a < b ? a : b) <= upper;
    case OR: case XOR: return a+b >= a && a+b <= upper;
    case SHR: return a <= upper;
    case SHL: return b < width && ((a << b) >> b) == a && (a << b) <= upper;
    default: return 0;
    }
}

static void projection(unsigned kind, unsigned op, Word a, Word b, Word c, Word d) {
    Query q = {.mode=1, .id=1, .count=4, .cert={DIRECT,1,6,kind}};
    q.code[1].op = BLOCK;
    Word args[] = {a,b,c,d};
    for (unsigned i = 0; i < 4; ++i)
        q.code[i+2] = (Inst){LITERAL,U64,0,(uint32_t)args[i],(uint32_t)(args[i] >> 32)};
    q.code[6] = (Inst){kind+23,U64,op,2,4};
    q.claims[1] = (Claim){kind,6,1,2,4};
    int ok;
    if (kind == ACCUMULATOR)
        ok = op == ADD && !a && b < 2 && !c && d == 1;
    else if (kind == RESIDUAL)
        ok = op == SUB && a+b >= a && c <= b && (d <= a || d-a <= c);
    else ok = bound(op,a,b,c,d);
    emit(&q, ok);
    if (!ok) return;
    /* Change one part of an otherwise accepted proof. In particular, test
       the claim's anchors separately from the certificate that names it. */
    for (unsigned i = 0; i < 4; ++i) {
        Query bad = q;
        bad.cert[i] ^= UINT64_C(1) << 32;
        emit(&bad, 0);
        bad = q;
        bad.code[i+2].op = 1;
        emit(&bad, 0);
        bad = q;
        bad.code[i+2].type = 4;
        emit(&bad, 0);
        forged += 3;
    }
#define FORGE(field, value) do { Query bad = q; bad.field = (value); emit(&bad,0); ++forged; } while (0)
    FORGE(id,0); FORGE(id,2); FORGE(count,3); FORGE(count,8);
    FORGE(cert[0],1); FORGE(cert[1],0); FORGE(cert[2],5); FORGE(cert[3],kind-1);
    FORGE(claims[1].path,2); FORGE(claims[1].site,7); FORGE(claims[1].a,3);
    FORGE(claims[1].b,5); FORGE(code[1].op,1); FORGE(code[6].type,4);
    FORGE(code[6].op,kind+22); FORGE(code[6].a,3); FORGE(code[6].b,5);
#undef FORGE
}

static void projections(void) {
    const Word points[] = {0,1,2,UINT64_MAX-1,UINT64_MAX};
    for (size_t i = 0; i < LENGTH(points); ++i)
        for (size_t j = 0; j < LENGTH(points); ++j)
            for (size_t k = 0; k < LENGTH(points); ++k)
                for (size_t l = 0; l < LENGTH(points); ++l) {
                    Word a=points[i], b=points[j], c=points[k], d=points[l];
                    projection(ACCUMULATOR, ADD, a,b,c,d);
                    projection(RESIDUAL, SUB, a,b,c,d);
                }
    projection(ACCUMULATOR,SUB,0,1,0,1);
    projection(RESIDUAL,ADD,1,0,0,1);
    const Word widths[] = {0,7,8,16,32,64,65};
    for (size_t i = 0; i < LENGTH(widths); ++i) {
        Word w = widths[i], m = w < 64 ? (UINT64_C(1) << w)-1 : UINT64_MAX;
        Word half = m/2;
        for (unsigned op = SHL; op <= XOR; ++op) {
            projection(BIT_BOUND,op,0,0,0,w);
            projection(BIT_BOUND,op,m,half,half,w);
            projection(BIT_BOUND,op,half,m-half,m,w);
            projection(BIT_BOUND,op,half,m-half,m-1,w);
            projection(BIT_BOUND,op,m,1,0,w);
            projection(BIT_BOUND,op,m+1,0,m,w);
            projection(BIT_BOUND,op,1,1,m+1,w);
        }
        projection(BIT_BOUND,SHL,1,w,m,w);
        projection(BIT_BOUND,SHL,1,w-1,half+1,w);
        projection(BIT_BOUND,SHL,1,w-1,half,w);
        projection(BIT_BOUND,SHL,m,1,m,w);
        projection(BIT_BOUND,ADD,0,0,0,w);
    }
}

/* Pin the 64-bit edges separately from the small exhaustive grid. Keep the
   claim, site, and certificate intact across the accepted and rejected rows:
   changing only a premise must force replay of the bound itself. */
static void edges(void) {
    const Word top = UINT64_C(1) << 63;
    const Word end = UINT64_MAX;
    const Extent left = {top,1,end,top-2,top};
    const Extent right[] = {
        {top,1,end,top,end},             /* touching */
        {top,1,end,top-1,end},           /* one byte shared */
        {top,1,end-1,top,end-1},         /* inconsistent root length */
        {top,2,end,top,end},             /* inconsistent root storage */
        {top,1,end,end,top},             /* inverted */
        {top,1,top,top,end},             /* upper endpoint past limit */
        {top,top+1,end,top,end},         /* unknown storage class */
        {0,1,end,top,end}                /* missing root */
    };
    for (size_t i = 0; i < LENGTH(right); ++i) {
        Query q = {.extents={left,right[i]}};
        int ok = separate(left,right[i]);
        if (ok != (i == 0)) exit(2);
        emit(&q,ok);
        q.extents[0] = right[i];
        q.extents[1] = left;
        emit(&q,ok);
    }
    /* These values have the same low word as 0 or 1. */
    projection(ACCUMULATOR,ADD,top,1,0,1);
    projection(ACCUMULATOR,ADD,0,top+1,0,1);
    projection(ACCUMULATOR,ADD,0,1,top,1);
    projection(ACCUMULATOR,ADD,0,1,0,top+1);
    /* floor+gap, prior<=gap and next<=floor+prior are separate obligations. */
    projection(RESIDUAL,SUB,top-1,top,3,top+2);
    projection(RESIDUAL,SUB,top,top,3,top+2);
    projection(RESIDUAL,SUB,top-1,top,top+1,top+2);
    projection(RESIDUAL,SUB,top-1,top,3,top+3);
    for (unsigned w = 8; w <= 64; w *= 2) {
        Word high = UINT64_C(1) << (w-1);
        projection(BIT_BOUND,SHL,3,w-2,high+high/2,w);
        projection(BIT_BOUND,SHL,3,w-2,high+high/2-1,w);
        projection(BIT_BOUND,AND,high+1,high,high-1,w);
        projection(BIT_BOUND,OR,high,7,high+6,w);
        projection(BIT_BOUND,XOR,high-1,2,high,w);
        projection(BIT_BOUND,SHR,high+1,1,high,w);
    }
}

int main(int argc, char **argv) {
    if (argc != 3 || !(input=fopen(argv[1],"wb")) || !(output=fopen(argv[2],"wb"))) return 1;
    extents();
    projections();
    edges();
    if (fclose(input) || fclose(output)) return 2;
    printf("extent_accept=%u extent_reject=%u direct_accept=%u direct_reject=%u forged_direct=%u\n",
           counts[0][1], counts[0][0], counts[1][1], counts[1][0], forged);
    return !(counts[0][0] && counts[0][1] && counts[1][0] > forged && counts[1][1] && forged);
}
