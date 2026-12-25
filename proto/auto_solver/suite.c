#include "blade.h"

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
    /* SIMD bit-select: replacing two masks and OR by an XOR blend. */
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

void build(VC *v, int id, bool bug) {
    static void (*const families[])(VC *, int, bool) = {
        slice, overflow, midpoint, bubble, ring, blend, spans, paths, frame, copy
    };
    init(v);
    families[id/10](v,id%10,bug);
}
