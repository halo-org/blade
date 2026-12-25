#include "gate.h"
#include <string.h>

static bool same(Binding a, Binding b) {
    return a.subject==b.subject && a.predicate==b.predicate && a.revision==b.revision;
}

static bool matches(Decl a, Decl b) {
    return same(a.binding,b.binding) && a.role==b.role && a.source==b.source &&
           a.length==b.length && (!a.length || !memcmp(a.literal,b.literal,a.length));
}

enum Verdict gate(Inventory db, Decl test, const Decl *prior, size_t count) {
    const Subject *subject=NULL;
    for (size_t i=0; i<db.count; ++i)
        if (same(db.subjects[i].binding,test.binding)) subject=&db.subjects[i];
    if (!subject || (!!test.length != !!test.literal)) return BAD_SOURCE;
    if (test.role==EXAMPLE) {
        if (subject->effect==PURE)
            for (size_t i=0; i<db.proofs; ++i)
                if (same(test.binding,db.proved[i])) return REDUNDANT;
        return UNTAGGED;
    }
    if (test.role==GENERATED) {
        Property p=subject->property;
        if (!p.holds || p.max<=p.min || p.max>LIMIT || test.trials<2 || test.length || test.source)
            return BAD_GENERATOR;
    } else {
        if (!test.source || !test.length || test.trials) return BAD_SOURCE;
        if (test.role==BOUNDARY && subject->effect==PURE) return BAD_SOURCE;
        if (test.role!=GOLDEN && test.role!=COUNTEREXAMPLE && test.role!=BOUNDARY) return BAD_SOURCE;
        bool registered=false;
        for (size_t i=0; i<db.receipts; ++i)
            if (matches(test,db.evidence[i])) registered=true;
        if (!registered) return BAD_SOURCE;
    }
    for (size_t i=0; i<count; ++i) if (matches(test,prior[i])) return DUPLICATE;
    return ACCEPT;
}

static uint32_t draw(uint64_t *s) {
    *s=*s*UINT64_C(6364136223846793005)+UINT64_C(1442695040888963407);
    return (uint32_t)(*s>>32);
}

static bool valid(Property p, const Sample *x) {
    return p.holds && p.min<=x->n && x->n<=p.max && p.max<=LIMIT;
}

enum RunStatus campaign(Property p, uint64_t seed, unsigned trials, bool mutant, Capture *out) {
    if (!out || !p.holds || p.min>p.max || p.max>LIMIT || !trials) return BAD_INPUT;
    Sample corpus[32]; // each retained input discovers at least one new edge
    *out=(Capture){0};
    for (unsigned t=0; t<trials; ++t) {
        Sample x={0};
        if (out->retained && (draw(&seed)&1)) {
            x=corpus[draw(&seed)%out->retained];
            if (x.n && (draw(&seed)&1)) {
                unsigned at=draw(&seed)%x.n;
                x.data[at]^=1u<<(draw(&seed)%8);
            } else if (x.n<p.max) x.data[x.n++]=(uint8_t)draw(&seed);
        } else {
            x.n=p.min+draw(&seed)%(p.max-p.min+1);
            for (unsigned i=0; i<x.n; ++i) x.data[i]=(uint8_t)draw(&seed);
        }
        Observation r=p.holds(&x,mutant);
        if (r.edges & ~out->coverage) corpus[out->retained++]=x;
        out->coverage |= r.edges;
        ++out->trials;
        if (r.fault) {
            out->original=out->seed=x;
            out->first=r;
            return FOUND;
        }
    }
    return PASS;
}

static bool preserves(Observation r, Observation original) {
    return original.fault && r.fault==original.fault &&
           (r.edges & original.cause)==original.cause && r.cause==original.cause;
}

static bool try_shrink(Property p, Capture *c, Sample candidate, int *score) {
    if (!valid(p,&candidate)) return false;
    ++c->attempts;
    Observation r=p.holds(&candidate,true);
    if (!preserves(r,c->first)) return false;
    // Among equal-size deletions prefer a path closest to the original.
    int overlap=__builtin_popcount(r.edges & c->first.edges);
    if (overlap<=*score) return false;
    *score=overlap;
    c->seed=candidate;
    return true;
}

static bool deletion(Property p, Capture *c) {
    Sample x=c->seed;
    for (unsigned n=x.n-p.min; n; --n) {
        int score=-1;
        for (unsigned at=0; at+n<=x.n; ++at) {
            Sample y=x;
            y.n-=n;
            memmove(y.data+at,y.data+at+n,y.n-at);
            try_shrink(p,c,y,&score);
        }
        if (score>=0) return true;
    }
    return false;
}

static bool fields(Property p, Capture *c) {
    // Product types: the high bit marks a sample, low bits are its price.
    // Never change eligibility when shrinking price; shrink flags separately.
    Sample x=c->seed;
    unsigned mask=p.domain==PRICE_LINES ? 127 : 255;
    for (unsigned i=0; i<x.n; ++i) {
        int score=-1;
        unsigned price=x.data[i]&mask, tag=x.data[i]&~mask;
        Sample y=x;
        if (price) {
            // A duplicate-triggered failure can require lowering equal fields together.
            for (unsigned j=0; j<x.n; ++j) if (y.data[j]==x.data[i]) y.data[j]=tag;
            if (try_shrink(p,c,y,&score)) return true;
            y=x;
        }
        y.data[i]=price;
        if (tag && try_shrink(p,c,y,&score)) return true;
        for (unsigned v=0; v<price; ++v) {
            y.data[i]=tag|v;
            if (try_shrink(p,c,y,&score)) return true;
        }
    }
    return false;
}

bool minimize(Property p, Capture *c) {
    if (!c || !valid(p,&c->seed) || !preserves(p.holds(&c->seed,true),c->first)) return false;
    // Lexicographic descent on count, then sum of fields. Reach a fixed point
    // under *every* contiguous deletion and every smaller typed field value.
    while (deletion(p,c) || fields(p,c)) {}
    memset(c->seed.data+c->seed.n,0,LIMIT-c->seed.n);
    return true;
}

bool regression(Property p, const Capture *c) {
    return c && valid(p,&c->seed) && preserves(p.holds(&c->seed,true),c->first) &&
           !p.holds(&c->seed,false).fault;
}
