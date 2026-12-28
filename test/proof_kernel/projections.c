/* Independent cases for the byte extents and proof projections.
   Query is the little-endian x86-64 wire record consumed by query.blade.
   No compiler declarations or generated certificates are inputs here. */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

typedef uint64_t Word;
typedef struct { Word root, storage, limit, lo, hi; } Extent;
typedef struct { uint8_t op, type; uint16_t aux; uint32_t a, b; } Inst;
typedef struct { uint32_t kind, site, path, a, b; } Claim;
typedef struct {
    Extent extents[2];
    Inst code[8];
    Claim claims[2];
    uint32_t mode, id, count, length;
    Word cert[24];
} Query;
_Static_assert(sizeof(Query) == 424, "unexpected query layout");
enum { EXTENT, PROJECTION, GUARD, IDENTITY, INDEXED, MODES };
enum { PARAMETER=1, LITERAL=2, BLOCK=23, POSTCONDITION=29 };
enum { BOOL=1, U8, U16, U32, U64, I8, I16, I32, I64 };
enum { GATE=2, EVALUATE, CYCLE, EQUALITY, CONFLICT, DIRECT=9 };
enum { NONZERO=3, SHIFT, POST=9, RETURN_POST=12, ACCUMULATOR=18, RESIDUAL, BIT_BOUND };
enum { ADD=3, SUB, DIV=6, REM, SHL=8, SHR, AND, OR, XOR, EQ, NE, LT, LE, GT, GE };
#define LENGTH(a) (sizeof(a)/sizeof((a)[0]))
static FILE *input, *output;
static unsigned counts[MODES][2], forged[MODES];

static void emit(const Query *q, int expected) {
    if (fwrite(q, sizeof *q, 1, input) != 1 || fputc(expected, output) == EOF) exit(2);
    ++counts[q->mode][expected];
}

#define FORGE(field, value) do { Query bad = q; bad.field = (value); \
    emit(&bad,0); ++forged[q.mode]; } while (0)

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

/* Model every nonempty pair of byte windows in a two-row frame by
   marking the bytes they occupy. Moving the frame against the last
   representable endpoint must not change any alias decision. */
static void byte_windows(void) {
    typedef uint8_t Frame[2][4];
    unsigned good=counts[EXTENT][1], bad=counts[EXTENT][0];
    for (unsigned high=0; high<2; ++high) for (Word storage=1; storage<=3; ++storage) {
        Word base=high ? UINT64_MAX-sizeof(Frame) : 0;
        Extent windows[36];
        unsigned mask[36], n=0;
        for (unsigned i=0; i<sizeof(Frame); ++i) {
            unsigned occupied=0;
            for (unsigned j=i; j<sizeof(Frame); ++j) {
                occupied |= 1u<<j;
                windows[n]=(Extent){7,storage,base+sizeof(Frame),base+i,base+j+1};
                mask[n++]=occupied;
            }
        }
        if (n!=LENGTH(windows)) exit(2);
        for (unsigned i=0; i<n; ++i) for (unsigned j=0; j<n; ++j) {
            Query q={.extents={windows[i],windows[j]}};
            emit(&q,!(mask[i] & mask[j]));
        }
    }
    /* Two ordered disjoint windows either touch (three endpoints)
       or leave a gap (four endpoints), chosen among nine boundaries. */
    if (counts[EXTENT][1]-good!=6*2*(84+126) ||
        counts[EXTENT][0]-bad!=6*(36*36-2*(84+126))) exit(2);
}

static void field_pairs(const Extent *parts, size_t n) {
    for (size_t i = 0; i < n; ++i) for (size_t j = 0; j < n; ++j) {
        Query q = {.extents={parts[i],parts[j]}};
        emit(&q, separate(parts[i],parts[j]));
        q.extents[1].root = 2;
        emit(&q, parts[i].storage != 2);
    }
}

/* The layout, including padding and element stride, comes from C, not
   from Blade. Exercise whole-record loans, nested fields, subwindows and
   adjacent array elements both locally and through argument roots. */
static void fields(void) {
    typedef struct { uint8_t tag; uint16_t left[3]; uint32_t right[2]; } Row;
    typedef struct { uint64_t count; Row rows[2]; } Record;
    for (Word storage = 1; storage <= 3; ++storage) {
#define FIELD(member) {1,storage,sizeof(Record),offsetof(Record,member), \
    offsetof(Record,member) + sizeof(((Record *)0)->member)}
        Extent parts[] = {
            {1,storage,sizeof(Record),0,sizeof(Record)}, FIELD(count), FIELD(rows),
            FIELD(rows[0]), FIELD(rows[0].tag), FIELD(rows[0].left),
            FIELD(rows[0].left[2]), FIELD(rows[0].right), FIELD(rows[0].right[1]),
            FIELD(rows[1]), FIELD(rows[1].tag), FIELD(rows[1].left), FIELD(rows[1].right)
        };
#undef FIELD
        field_pairs(parts,LENGTH(parts));

        /* The two words touch. A two-byte window crossing their common
           endpoint overlaps each of them, but each byte alone touches
           just one field. */
        typedef struct { uint64_t left, right; } Pair;
        const Word mid = offsetof(Pair,right), end = sizeof(Pair);
        Extent pair[] = {
            {1,storage,end,0,end}, {1,storage,end,0,mid}, {1,storage,end,mid,end},
            {1,storage,end,mid-1,mid}, {1,storage,end,mid,mid+1}, {1,storage,end,mid-1,mid+1}
        };
        field_pairs(pair,LENGTH(pair));
    }
}

/* Place the last row flush with the maximum representable endpoint.
   Test each row against its children, its neighbors and a window that
   straddles the two rows by a single byte on each side. */
static void array_frames(void) {
    typedef uint32_t Row[3];
    typedef Row Table[4];
    const Word limit=UINT64_MAX, base=limit-sizeof(Table);
    for (Word storage=1; storage<=3; ++storage) {
        Extent parts[1+4*(1+3)+3*3];
        size_t n=0;
        parts[n++]=(Extent){1,storage,limit,base,limit};
        for (Word i=0; i<4; ++i) {
            Word lo=base+i*sizeof(Row);
            parts[n++]=(Extent){1,storage,limit,lo,lo+sizeof(Row)};
            for (Word j=0; j<3; ++j) {
                Word cell=lo+j*sizeof(uint32_t);
                parts[n++]=(Extent){1,storage,limit,cell,cell+sizeof(uint32_t)};
            }
            if (i) {
                parts[n++]=(Extent){1,storage,limit,lo-1,lo};
                parts[n++]=(Extent){1,storage,limit,lo,lo+1};
                parts[n++]=(Extent){1,storage,limit,lo-1,lo+1};
            }
        }
        if (n!=LENGTH(parts)) exit(2);
        field_pairs(parts,n);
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
    Query q = {.mode=kind == RETURN_POST ? INDEXED : PROJECTION, .length=7,
               .id=1, .count=4, .cert={DIRECT,1,6,kind}};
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
    else if (kind == RETURN_POST)
        ok = (op == LE && a <= b && b <= c && c <= d) ||
             (op == EQ && a == b && b == c && c == d);
    else ok = bound(op,a,b,c,d);
    emit(&q, ok);
    if (!ok) return;
    /* Change one part of an otherwise accepted proof. In particular, test
       the claim's anchors separately from the certificate that names it. */
    for (unsigned i = 0; i < 4; ++i) {
        FORGE(cert[i], q.cert[i] ^ (UINT64_C(1) << 32));
        FORGE(cert[i], q.cert[i] ^ (UINT64_C(1) << 63));
        FORGE(code[i+2].op, PARAMETER);
        FORGE(code[i+2].type, U32);
    }
    FORGE(id,UINT32_MAX); FORGE(count,5); FORGE(length,6);
    FORGE(claims[1].kind,kind+1);
    FORGE(id,0); FORGE(id,2); FORGE(count,3); FORGE(count,8);
    FORGE(cert[0],1); FORGE(cert[1],0); FORGE(cert[2],5); FORGE(cert[3],kind-1);
    FORGE(claims[1].path,2); FORGE(claims[1].site,7); FORGE(claims[1].a,3);
    FORGE(claims[1].b,5); FORGE(code[1].op,1); FORGE(code[6].type,4);
    FORGE(code[6].op,kind+22); FORGE(code[6].a,3); FORGE(code[6].b,5);
    if (kind == RETURN_POST) {
        FORGE(code[6].type,U8); FORGE(code[6].type,U16);
        FORGE(code[6].aux,ADD); FORGE(length,8);
    }
}

/* For each legal immediate, shift the largest input that still fits.
   Then lower the postcondition, raise the input or alter only the high
   half of the count. None may reuse the successful certificate. */
static void shift_limits(void) {
    unsigned accepted=counts[PROJECTION][1], rejected=counts[PROJECTION][0];
    unsigned edits=forged[PROJECTION];
    for (unsigned width=8; width<=64; width*=2) {
        Word mask=UINT64_MAX >> (64-width);
        for (unsigned n=0; n<width; ++n) {
            /* A bounded right-shift count includes zero, so even the
               single high bit of the input must fit the output bound. */
            Word bit=UINT64_C(1)<<n;
            projection(BIT_BOUND,SHR,bit,n,bit,width);
            projection(BIT_BOUND,SHR,bit,n,bit-1,width);
            Word last=mask >> n, result=last << n;
            projection(BIT_BOUND,SHL,last,n,result,width);
            projection(BIT_BOUND,SHL,last,n,result-1,width);
            if (last != UINT64_MAX) projection(BIT_BOUND,SHL,last+1,n,result,width);
            projection(BIT_BOUND,SHL,last,(UINT64_C(1)<<32)+n,result,width);
        }
    }
    if (counts[PROJECTION][1]-accepted != 240 ||
        counts[PROJECTION][0]-rejected != 479+forged[PROJECTION]-edits) exit(2);
}

/* Split each width at odd bit positions. The disjoint low and high
   fields attain the full-width OR/XOR bound. Raising either limit by
   one overflows the sum used to bound these operations. */
static void split_fields(void) {
    unsigned good=counts[PROJECTION][1], bad=counts[PROJECTION][0];
    unsigned edits=forged[PROJECTION];
    for (unsigned width=8; width<=64; width*=2) {
        Word mask=UINT64_MAX>>(64-width), top=UINT64_C(1)<<(width-1);
        for (unsigned n=1; n<width; n+=2) {
            Word bit=UINT64_C(1)<<(n-1), low=bit*2-1, high=mask^low;
            for (unsigned op=OR; op<=XOR; ++op) {
                projection(BIT_BOUND,op,high,low,mask,width);
                projection(BIT_BOUND,op,high,low,mask-1,width);
                projection(BIT_BOUND,op,high,low+1,mask,width);
            }
            projection(BIT_BOUND,SHL,bit,width-n,top,width);
            projection(BIT_BOUND,SHL,bit,width-n,top-1,width);
            projection(BIT_BOUND,SHL,bit,width-n+1,mask,width);
        }
    }
    if (counts[PROJECTION][1]-good!=180 || forged[PROJECTION]-edits<6660 ||
        counts[PROJECTION][0]-bad!=360+forged[PROJECTION]-edits) exit(2);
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

/* Nonzero is a claim about the divisor, not the sign of the quotient.
   A signed literal is interpreted in the destination width. Cast with
   the corresponding C unsigned type to check the exact low bits without
   ever performing a potentially undefined division or shift. */
static int nonzero(unsigned type, Word bits) {
    switch (type) {
    case U8:  return bits && bits<=UINT8_MAX;
    case U16: return bits && bits<=UINT16_MAX;
    case U32: return bits && bits<=UINT32_MAX;
    case I8:  return (uint8_t)bits!=0;
    case I16: return (uint16_t)bits!=0;
    case I32: return (uint32_t)bits!=0;
    case I64: case U64: return bits!=0;
    default: exit(2);
    }
}

static void operand_guard(unsigned type, unsigned op, Word bits, int ok) {
    unsigned kind=op==DIV || op==REM ? NONZERO : SHIFT;
    Query q={.mode=PROJECTION,.id=1,.length=5,.count=4,.cert={DIRECT,1,4,kind}};
    q.code[1].op=BLOCK;
    q.code[2]=(Inst){PARAMETER,type,0,0,0};
    q.code[3]=(Inst){LITERAL,type,0,(uint32_t)bits,(uint32_t)(bits>>32)};
    q.code[4]=(Inst){op,type,0,2,3};
    q.claims[1]=(Claim){kind,4,1,2,3};
    emit(&q,ok);
    if (!ok) return;
    FORGE(code[2].type,BOOL); FORGE(code[3].type,BOOL); FORGE(code[4].type,BOOL);
    FORGE(code[3].op,PARAMETER); FORGE(code[4].op,SUB);
    FORGE(claims[1].b,2); FORGE(code[4].b,2);
    FORGE(cert[3],kind==NONZERO ? SHIFT : NONZERO);
}

static void operand_guards(void) {
    unsigned good=counts[PROJECTION][1], bad=counts[PROJECTION][0];
    for (unsigned type=U8; type<=I64; ++type) {
        unsigned width=8u<<((type-U8)%4);
        for (unsigned op=DIV; op<=REM; ++op) {
            operand_guard(type,op,0,0);
            operand_guard(type,op,UINT64_MAX,nonzero(type,UINT64_MAX));
            for (unsigned bit=0; bit<64; ++bit) {
                Word one=UINT64_C(1)<<bit;
                operand_guard(type,op,one,nonzero(type,one));
                operand_guard(type,op,~one,nonzero(type,~one));
            }
        }
        /* Signed shifts have no direct unsigned-shift proof. In particular
           neither a truncated high word nor a hardware-masked count may
           turn an out-of-range operand into a valid shift certificate. */
        for (unsigned op=SHL; op<=SHR; ++op) for (unsigned n=0; n<=width+1; ++n) {
            operand_guard(type,op,n,type<=U64 && n<width);
            operand_guard(type,op,(UINT64_C(1)<<32)+n,0);
        }
    }
    unsigned accepted=counts[PROJECTION][1]-good, rejected=counts[PROJECTION][0]-bad;
    if (accepted!=1370 || rejected!=12694) exit(2);
    printf("operand_guard_accept=%u operand_guard_reject=%u\n",accepted,rejected);
}

/* A widened indexed load may return every value of its element type. */
static void indexed(void) {
    const Word maxima[] = {UINT8_MAX, UINT16_MAX, UINT32_MAX};
    for (size_t i = 0; i < LENGTH(maxima); ++i) {
        Word m = maxima[i];
        for (size_t j = 0; j < LENGTH(maxima); ++j)
            projection(RETURN_POST,LE,0,m,maxima[j],maxima[j]);
        projection(RETURN_POST,LE,0,m,m-1,m-1);
        projection(RETURN_POST,LE,0,m,m+1,m+1);
        projection(RETURN_POST,LE,0,m+1,m,m);
        projection(RETURN_POST,LE,m+1,m,m,m);
        projection(RETURN_POST,LE,0,m,m,m-1);
        projection(RETURN_POST,EQ,m,m,m,m);
        projection(RETURN_POST,EQ,0,m,m,m);
    }
}

/* A change in the upper word must still be visible when all low words
   agree. Keep the three links of the LE chain independently essential. */
static void wide_indexed(void) {
    projection(RETURN_POST,EQ,UINT64_MAX,UINT64_MAX,UINT64_MAX,UINT64_MAX);
    projection(RETURN_POST,EQ,UINT64_MAX,UINT64_MAX,UINT64_MAX,UINT32_MAX);
    const Word unit = UINT64_C(1) << 32;
    const Word mid[] = {unit, UINT64_C(1)<<63, UINT64_MAX-unit};
    for (size_t i=0; i<LENGTH(mid); ++i) {
        Word m=mid[i], lo=m-unit, hi=m+unit;
        projection(RETURN_POST,LE,lo,m,m,hi);
        projection(RETURN_POST,LE,hi,m,m,hi);
        projection(RETURN_POST,LE,lo,hi,m,hi);
        projection(RETURN_POST,LE,lo,m,m,lo);
        projection(RETURN_POST,EQ,m,m,m,m);
        projection(RETURN_POST,EQ,m,m,hi,m);
    }
}

static void corrupt_post(Query q) {
    unsigned site = q.claims[1].site;
    FORGE(claims[1].site,site-1); FORGE(claims[1].path,2);
    FORGE(claims[1].a,2); FORGE(code[site].a,2); FORGE(code[site].b,1);
    FORGE(code[site].op,BLOCK); FORGE(length,site); FORGE(id,UINT32_MAX);
    FORGE(length,UINT32_MAX); FORGE(count,q.count-1); FORGE(count,q.count-4); FORGE(count,q.count+4);
    for (unsigned i = 0; i < q.count; i += 4) {
        FORGE(cert[i],UINT64_MAX); FORGE(cert[i+3],1);
    }
}

/* A getter and a matched constructor member project to x == x. Add a
   second independent parameter to distinguish a swapped member of the
   same type. Numeric goals can also be proved by bitwise evaluation. */
static void identities(void) {
    for (unsigned type = BOOL; type <= U64; ++type)
        for (unsigned a = 2; a <= 3; ++a) for (unsigned b = 2; b <= 3; ++b) {
            unsigned goal = a == 2 && b == 2 ? 3 : 4;
            Query q = {.mode=IDENTITY, .length=goal+2, .id=1, .count=8,
                       .cert={type == BOOL ? EQUALITY : EVALUATE,goal,0,0,CONFLICT}};
            q.code[1].op = BLOCK;
            for (unsigned i = 2; i < goal; ++i)
                q.code[i] = (Inst){PARAMETER,type,0,i-2,0};
            q.code[goal] = (Inst){EQ,BOOL,0,a,b};
            q.code[goal+1] = (Inst){POSTCONDITION,BOOL,0,goal,0};
            q.claims[1] = (Claim){POST,goal+1,1,goal,0};
            emit(&q,a == b);
            if (a != b) continue;
            corrupt_post(q);
            FORGE(code[goal].op,NE); FORGE(code[goal].a,goal);
            FORGE(code[goal].b,UINT32_MAX); FORGE(cert[1],UINT64_MAX);
            FORGE(cert[2],1);
        }
}

static int relation(unsigned op, Word x, Word y) {
    switch (op) {
    case EQ: return x == y;
    case NE: return x != y;
    case LT: return x < y;
    case LE: return x <= y;
    case GT: return x > y;
    case GE: return x >= y;
    default: exit(2);
    }
}

/* The two operands are shared after alias/constant matching. Check the
   complete truth table (<, =, >) independently of the proof recipe. */
static void guard(unsigned test, unsigned claim, Word constant) {
    Word y = constant ? constant : 1;
    int ok = 1;
    /* y+1 can be UINT64_MAX. Do not increment the operand past it. */
    for (unsigned i = 0; i < 3; ++i) {
        Word x = y-1+i;
        ok &= relation(test,x,y) ^ relation(claim,x,y);
    }
    Query q = {.mode=GUARD, .length=8, .id=1, .count=24,
               .cert={GATE,6,1,0, GATE,6,2,0, 0,0,0,0, 0,0,0,0,
                      CONFLICT,8,0,0, CONFLICT,0,0,0}};
    q.code[1].op = BLOCK;
    q.code[2] = (Inst){PARAMETER,U64,0,0,0};
    q.code[3] = constant ? (Inst){LITERAL,U64,0,(uint32_t)y,(uint32_t)(y >> 32)}
                         : (Inst){PARAMETER,U64,0,1,0};
    q.code[4] = (Inst){test,BOOL,0,2,3};
    q.code[5] = (Inst){claim,BOOL,0,2,3};
    q.code[6] = (Inst){XOR,BOOL,0,4,5};
    q.code[7] = (Inst){POSTCONDITION,BOOL,0,6,0};
    q.claims[1] = (Claim){POST,7,1,6,0};
    /* Negated XOR equates bits 4 and 5. Exclude both being true and
       both being false by congruence or by two strict-order cycles.
       Propagating first with bit 4 false, then unconditionally, closes. */
    const Word a = 8, b = 16;
    if (test == EQ || test == NE) {
        q.cert[8] = q.cert[12] = EQUALITY;
        q.cert[9] = 4; q.cert[10] = test == EQ ? b << 30 : b;
        q.cert[13] = 5; q.cert[14] = test == EQ ? a : a << 30;
    } else {
        q.cert[8] = q.cert[12] = CYCLE;
        q.cert[9] = a | b; q.cert[13] = (a | b) << 30;
    }
    emit(&q,ok);
    if (!ok) return;
    corrupt_post(q);
    FORGE(code[6].a,5); FORGE(code[6].b,4); FORGE(code[6].op,AND);
    FORGE(code[5].b,2); FORGE(code[5].a,UINT32_MAX);
    FORGE(code[6].b,8); FORGE(code[7].a,4);
    FORGE(cert[1],7); FORGE(cert[2],4); FORGE(cert[9],UINT64_MAX);
    FORGE(cert[17],UINT64_C(1) << 60);
}

int main(int argc, char **argv) {
    if (argc != 3 || !(input=fopen(argv[1],"wb")) || !(output=fopen(argv[2],"wb"))) return 1;
    extents();
    fields();
    array_frames();
    byte_windows();
    projections();
    edges();
    indexed();
    wide_indexed();
    shift_limits();
    split_fields();
    operand_guards();
    identities();
    for (unsigned test = EQ; test <= GE; ++test) for (unsigned claim = EQ; claim <= GE; ++claim) {
        guard(test,claim,0);
        guard(test,claim,4096);
        guard(test,claim,UINT32_MAX);
        guard(test,claim,UINT64_C(1) << 32);
        guard(test,claim,(UINT64_C(1) << 32) + 1);
        guard(test,claim,UINT64_C(1) << 63);
        guard(test,claim,UINT64_MAX-1);
    }
    if (fclose(input) || fclose(output)) return 2;
    const char *names[] = {"extent","direct","guard","identity","indexed"};
    for (unsigned i = 0; i < MODES; ++i) {
        printf("%s_accept=%u %s_reject=%u", names[i], counts[i][1], names[i], counts[i][0]);
        if (i != EXTENT) printf(" forged_%s=%u", names[i], forged[i]);
        putchar('\n');
        if (!counts[i][1] || counts[i][0] <= forged[i] || (i != EXTENT && !forged[i])) return 1;
    }
    return !(counts[EXTENT][0] + counts[EXTENT][1] == 11447 + 3*2*26*26 + 6*36*36 &&
             counts[GUARD][1] == 42 && counts[IDENTITY][1] == 10 && counts[INDEXED][1] == 19);
}
