#include "corpus.h"
#include "cases.h"

/* 10 families x 10 shapes. Every obligation also has a deliberately
   broken variant for which a checked concrete counterexample is required. */
static void slice(VC *v, int i, bool bug) {
    int start = integer(v), cursor = integer(v), end = integer(v), n = integer(v);
    int chunk = 1 << (i/2), padding = i % 2;
    assume(v, le(v, 0, start, 0));
    assume(v, le(v, start, cursor, 0));
    assume(v, le(v, cursor, end, -chunk + bug));
    assume(v, le(v, end, n, -padding));
    /* Last lane of a padded read is strictly below n. */
    assume(v, -le(v, cursor, n, -chunk-padding));
}

static void overflow(VC *v, int i, bool bug) {
    int w = (int[]){8, 16, 32, 48, 64}[i/2];
    uint64_t max = UINT64_MAX >> (64-w), stride = i % 2 ? 24 : 1;
    Word x = bits(v, w);
    range(v, x, 0, max-stride+bug);
    assume(v, -ule(v, x, add(v, x, literal(w, stride))));
}

static void midpoint(VC *v, int i, bool bug) {
    int w = (int[]){8, 12, 16, 24, 32}[i/2];
    Word l = bits(v, w), h = bits(v, w);
    /* Overflow-free average in a binary search over [l,h). */
    assume(v, bug && i%2 ? ule(v,l,h) : -ule(v,h,l));
    Word common = band(v, l, h), diff = bxor(v, l, h);
    Word m = bug && !(i%2) ? shift(add(v,l,h), -1) : add(v,common,shift(diff,-1));
    assume(v, i%2 ? ule(v,h,m) : -ule(v,l,m));
}

static void implies_equal(VC *v, int guard, int a, int b) {
    assume(v, either(v, -guard, le(v,a,b,0)));
    assume(v, either(v, -guard, le(v,b,a,0)));
}

static void bubble(VC *v, int i, bool bug) {
    /* A left-to-right pass maintains max(prefix) at the frontier. */
    int first = integer(v), top = first;
    for (int j = 0; j <= i; ++j) {
        int item = integer(v), next = integer(v), take = le(v,top,item,0);
        if (bug && j == i) take = -take;
        implies_equal(v, take, next, item);
        implies_equal(v, -take, next, top);
        top = next;
    }
    assume(v, -le(v,first,top,0));
}

static void ring(VC *v, int i, bool bug) {
    int w = 16, capacity = 1 << (i+3), step = 1+i/2;
    Word x = bits(v, w);
    range(v, x, 0, capacity-1);
    Word forward = add(v,x,literal(w, step));
    Word wrapped = add(v,x,literal(w, step-capacity));
    Word y = band(v,forward,literal(w,capacity-1));
    int wrap = ule(v,literal(w,capacity-step+bug),x);
    int yes = both(v,wrap,same(v,y,wrapped));
    int no = both(v,-wrap,same(v,y,forward));
    assume(v, -either(v,yes,no));
}

static void blend(VC *v, int i, bool bug) {
    /* SIMD bit-select: replacing two masks and OR by an G_XOR blend. */
    int w = (int[]){8, 16, 24, 32, 64}[i/2];
    Word a = bits(v,w), b = bits(v,w);
    Word m = i%2 ? bits(v,w) : literal(w,UINT64_C(0x00ff00ff00ff00ff));
    Word inverse = bxor(v,m,literal(w,UINT64_MAX));
    Word left = band(v,a,m), right = band(v,b,inverse);
    Word spec = bor(v,left,right);
    Word fast = bxor(v,b,band(v,bxor(v,a,b),bug ? inverse : m));
    assume(v, -same(v,spec,fast));
}

static void spans(VC *v, int i, bool bug) {
    int x = integer(v), y = integer(v), p = integer(v), q = integer(v);
    int n = 1 << (i/2), m = n + i%2;
    /* Either allocation may precede the other in the address space. */
    int before = le(v,x,y,-n+bug), after = le(v,y,x,-m);
    assume(v, either(v,before,after));
    assume(v, le(v,x,p,0)); assume(v, le(v,p,x,n-1));
    assume(v, le(v,y,q,0)); assume(v, le(v,q,y,m-1));
    assume(v, le(v,p,q,0)); assume(v, le(v,q,p,0));
}

static void paths(VC *v, int i, bool bug) {
    int x = fresh(v), y = fresh(v), handle = fresh(v);
    assume(v, equal(v,x,handle)); assume(v, equal(v,handle,y));
    /* Equal handles yield equal reads through the same immutable path. */
    for (int j = 0; j <= i; ++j) {
        int field = fresh(v);
        x = app(v, 2+j, x, field);
        y = app(v, 2+j+(bug && j == i), y, field);
    }
    assume(v, -equal(v,x,y));
}

static void frame(VC *v, int i, bool bug) {
    Array a[11];
    a[0] = array(1);
    int victim = fresh(v);
    for (int j = 0; j <= i; ++j) {
        int index = fresh(v), value = fresh(v);
        if (!bug || j != i) assume(v, -equal(v,index,victim));
        a[j+1] = store(&a[j],index,value);
    }
    int old = select_at(v,&a[0],victim), now = select_at(v,&a[i+1],victim);
    assume(v, -equal(v,old,now));
}

static void copy(VC *v, int i, bool bug) {
    /* Forward copy: check one destination read, allowing earlier writes
       to alias it but excluding subsequent clobbers. */
    Array src = array(1), dst[12];
    int index[11], focus = i/2;
    dst[0] = array(2);
    for (int j = 0; j < i+2; ++j) {
        index[j] = fresh(v);
        if (j > focus) assume(v, -equal(v,index[j],index[focus]));
        int value = select_at(v,&src,index[j]);
        if (bug && j == focus) value = fresh(v);
        dst[j+1] = store(&dst[j],index[j],value);
    }
    int old = select_at(v,&src,index[focus]), now = select_at(v,&dst[i+2],index[focus]);
    assume(v, -equal(v,old,now));
}

static void system_case(VC *v, int id, bool bug) {
    static void (*const families[])(VC *, int, bool) = {
        slice, overflow, midpoint, bubble, ring, blend, spans, paths, frame, copy
    };
    init(v);
    families[id/10](v,id%10,bug);
}

_Static_assert(sizeof good / sizeof *good == 45 && sizeof bad / sizeof *bad == 15,
               "word corpus size");

/* The slot is extracted from a byte address. A checked store only reaches
   the readback address when the slot is in bounds. Prove read-after-write. */
static void indexed(VC *v, int i, bool bug) {
    unsigned stride = 1 + i % 5, count = 1u << (i % 5 + 2);
    Word x = bits(v,64), slot = shift(x, -(int)stride);
    slot = band(v, slot, literal(64,count-1));
    BV limit = {64,6,{U64,NIL},{X0, I(SHR,0,stride), K(count-1), B(AND,1,2),
                                 K(count-bug), B(ULT,3,4)}};
    int safe = predicate(v, limit, x, literal(64,0));
    int target = fresh(v), read = fresh(v), value = fresh(v);
    Array memory = array(1), changed = store(&memory,target,value);
    int hit = equal(v,target,read);
    if (i < 5) {
        assume(v, either(v,-safe,hit));
        assume(v, -equal(v,select_at(v,&changed,read),value));
    } else {
        /* Separate banks cannot alias: the second bank sets one extra bit. */
        Word next = bor(v,slot,literal(64,count));
        int separate = -same(v,slot,next);
        assume(v, either(v,-both(v,safe,separate),-hit));
        int old = select_at(v,&memory,read), now = select_at(v,&changed,read);
        assume(v, -equal(v,old,now));
    }
}

/* SHA-256 rotate implementation and safe extraction of a schedule lane.
   Only local word semantics and buffer bounds are checked. */
static void schedule(VC *v, int i, bool bug) {
    unsigned n = (unsigned[]){2,13,22,6,11}[i];
    Word x = bits(v,32), rot = bor(v,shift(x,-(int)n),shift(x,32-(int)n));
    BV limit = {32,6,{U32,NIL},{X0, I(ROR,0,n), K(15), B(AND,1,2),
                                 K(16-bug), B(ULT,3,4)}};
    BV lower = {32,6,{U32,NIL},{X0,I(SHL,0,32-n),I(SHR,0,n),B(OR,1,2),
                                 I(ROL,0,32-n),B(EQ,3,4)}};
    int safe = predicate(v,limit,x,literal(32,0));
    int exact = predicate(v,lower,x,literal(32,0));
    Word reconstructed = bor(v,shift(rot,(int)n),shift(rot,(int)n-32));
    assume(v,-both(v,both(v,safe,exact),same(v,reconstructed,x)));
}

/* A page-aligned ELF file offset rounded up by at most pad bytes.
   Difference logic supplies slack for the following section. */
static void elf(VC *v, int i, bool bug) {
    unsigned pad = (1u << (i+4))-1;
    Word x = bits(v,64);
    range(v,x,0,W-pad);
    BV align = {64,6,{R(0,W-pad),NIL},{X0,K(pad),B(ADD,0,1),K(W-pad),B(AND,2,3),B(ULE,0,4)}};
    int monotone = predicate(v,align,x,literal(64,0));
    Word offset = band(v,add(v,x,literal(64,pad)),literal(64,W-pad));
    int aligned = same(v,band(v,offset,literal(64,pad)),literal(64,0));
    int pos=integer(v), end=integer(v), file=integer(v);
    assume(v,le(v,pos,end,-(int)pad+bug));
    assume(v,le(v,end,file,-64));
    assume(v,-both(v,both(v,monotone,aligned),le(v,pos,file,-64-(int)pad)));
}

void build(VC *v, int id, bool bug) {
    if (id < SYSTEMS) { system_case(v,id,bug); return; }
    init(v);
    id -= SYSTEMS;
    if (id < 10) indexed(v,id,bug);
    else if (id < 15) schedule(v,id-10,bug);
    else if (id < MIXED) elf(v,id-15,bug);
    else {
        BV formula = (bug ? bad : good)[id-MIXED].vc;
        Word x=bits(v,formula.w), y=bits(v,formula.w);
        assume(v,-predicate(v,formula,x,y));
    }
}
