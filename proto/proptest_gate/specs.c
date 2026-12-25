#include "specs.h"
#include "s1.h"
#include <stdlib.h>

// Native subject for grammar/examples/quicksort.blade on a small u32 subdomain.
static void quicksort(uint8_t *a,unsigned n,uint32_t *edges) {
    if (n<2) return;
    unsigned p=0;
    for (unsigned i=0; i<n-1; ++i) {
        if (a[i]<=a[n-1]) {
            *edges |= a[i]==a[n-1] ? 1 : 2;
            uint8_t tmp=a[i]; a[i]=a[p]; a[p++]=tmp;
        } else *edges |= 4;
    }
    uint8_t tmp=a[p]; a[p]=a[n-1]; a[n-1]=tmp;
    quicksort(a,p,edges);
    quicksort(a+p+1,n-p-1,edges);
}

static Observation sorted(const Sample *x,bool mutant) {
    Observation r={0};
    Sample a=*x;
    // Mutant: confuse the last index with the exclusive end.
    quicksort(a.data,a.n-(mutant && a.n>0),&r.edges);
    for (unsigned i=1; i<a.n; ++i) if (a.data[i-1]>a.data[i]) {
        r.edges |= 8; r.cause=8; r.fault=1;
    }
    return r;
}

static Observation permutation(const Sample *x,bool mutant) {
    Observation r={0};
    Sample a=*x;
    quicksort(a.data,a.n,&r.edges);
    int counts[256]={0};
    for (unsigned i=0; i<a.n; ++i) {
        ++counts[x->data[i]];
        // Mutant: remove duplicate rows as if the output were a set.
        if (mutant && i && a.data[i]==a.data[i-1]) r.edges |= 8;
        else --counts[a.data[i]];
    }
    for (unsigned i=0; i<a.n; ++i) if (counts[x->data[i]]) {
        r.cause=8; r.fault=2; break;
    }
    return r;
}

static bool token(const Tree *t,unsigned i,const char *name) {
    Node n=t->nodes[i];
    if (!strcmp(name,"a") && n.rule!=NAME) return false;
    return n.len==strlen(name) && !memcmp(t->src+n.pos,name,n.len);
}

// Closed predicate registry: require exact argument shape and old-state binding.
// An unsupported contract must not silently weaken the generated property.
static bool bind(const Tree *t,Property *order,Property *bag) {
    const Node *nodes=t->nodes;
    unsigned fn=1;
    while (fn<t->count && nodes[fn].rule!=FN) fn=nodes[fn].end;
    if (fn>=t->count || !token(t,fn+1,"quicksort")) return false;
    unsigned i=fn+1;
    while (i<nodes[fn].end && nodes[i].rule!=SPEC) i=nodes[i].end;
    if (i==nodes[fn].end) return false;
    unsigned end=nodes[i].end;
    unsigned req=i+1;
    if (nodes[req].end!=req+5 || nodes[req+1].rule!=LE || nodes[req+2].rule!=LEN ||
        !token(t,req+3,"a") || nodes[req+4].rule!=INTEGER || nodes[req+4].len>8) return false;
    unsigned bound=0;
    for (unsigned j=0; j<nodes[req+4].len; ++j) {
        unsigned d=t->src[nodes[req+4].pos+j]-'0';
        if (d>9) return false;
        bound=bound*10+d;
    }
    unsigned max=bound<LIMIT ? bound : LIMIT;
    bool found_order=false,found_bag=false;
    for (i=req+6; i<end; i=nodes[i].end) {
        if (!found_order && token(t,i,"sorted") && nodes[i].end==i+2 && token(t,i+1,"a"))
            found_order=true;
        else if (!found_bag && token(t,i,"permutation") && nodes[i].end==i+4 &&
                 nodes[i+1].rule==OLD && token(t,i+2,"a") && token(t,i+3,"a")) found_bag=true;
        else return false;
    }
    if (!found_order || !found_bag || max<2) return false;
    *order=(Property){sorted,0,max,RAW};
    *bag=(Property){permutation,0,max,RAW};
    return true;
}

bool bind_sort(const char *src,size_t len,Property *ordered,Property *permuted) {
    Tree t={.core=true};
    bool ok=parse(&t,src,len) && bind(&t,ordered,permuted);
    free(t.nodes);
    return ok;
}

// Product intent: promotional samples must not buy free shipping.
Observation shipping(const Sample *x,bool mutant) {
    Observation r={0};
    unsigned invoice=0, charged=0;
    for (unsigned i=0; i<x->n; ++i) {
        unsigned v=x->data[i], price=v&127;
        if (v&128) r.edges |= 1;
        else { charged+=price; r.edges |= 2; }
        if (mutant || v<128) invoice+=price;
    }
    if (invoice>=100) r.edges |= 4;
    if ((invoice>=100)!=(charged>=100)) { r.cause=1|4; r.fault=3; }
    return r;
}

Observation add_flags(const Sample *x,bool mutant) {
    Observation r={0};
    for (unsigned i=1; i<x->n; ++i) {
        uint8_t a=x->data[i-1], b=x->data[i], sum=a, carry;
        __asm__ volatile("addb %2,%0; setc %1" : "+q"(sum), "=q"(carry) : "q"(b) : "cc");
        unsigned model=(unsigned)a+b;
        r.edges |= carry ? 1 : 2;
        if (sum!=(uint8_t)model || carry!=(model>=(mutant?257u:256u))) {
            r.fault=4; r.cause=1; break;
        }
    }
    return r;
}

Observation shift_flags(const Sample *x,bool mutant) {
    Observation r={0};
    for (unsigned i=0; i<x->n; ++i) {
        uint8_t a=x->data[i], shifted=a, carry;
        __asm__ volatile("shlb $1,%0; setc %1" : "+q"(shifted), "=q"(carry) : : "cc");
        r.edges |= carry ? 1 : 2;
        if (shifted!=(uint8_t)(a*2) || carry!=((a>>(mutant?6:7))&1)) {
            r.fault=5; r.cause=carry ? 1 : 2; break;
        }
    }
    return r;
}
