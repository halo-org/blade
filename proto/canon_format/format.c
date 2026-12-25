#include "canon.h"
#include <stdlib.h>

enum { WIDTH=88, MAX_INDENT=64 };
typedef struct { unsigned lo, hi, digit; } Group;

static unsigned key(const Tree *t, Node n, unsigned j) {
    return j<n.len ? (unsigned char)t->src[n.pos+j] : 0;
}

/* Imports and exports are sets of atom names. Stable MSD radix partitions
 * take constant work per character, with a fixed ASCII bucket count.
 * A worklist, not recursion, handles arbitrarily long common prefixes. */
static bool order(Tree *t, unsigned list, Output *o) {
    Node *v=t->nodes+list+1;
    unsigned n=t->nodes[list].end-list-1;
    if (n<2) return true;
    Node *tmp=malloc(n*sizeof *tmp);
    Group *todo=malloc(n*sizeof *todo);
    bool ok=false;
    if (!tmp || !todo) goto done;
    unsigned count=1;
    todo[0]=(Group){0,n,0};
    while (count) {
        Group g=todo[--count];
        unsigned freq[128]={0}, start[128];
        o->scanned+=g.hi-g.lo;
        for (unsigned j=g.lo; j<g.hi; ++j) ++freq[key(t,v[j],g.digit)];
        if (freq[0]>1) goto done; /* duplicate set member */
        if (freq[key(t,v[g.lo],g.digit)]==g.hi-g.lo) {
            ++g.digit;
            todo[count++]=g;
            continue;
        }
        for (unsigned j=0, at=g.lo; j<128; ++j) {
            start[j]=at;
            if (freq[j]>1) todo[count++]=(Group){at,at+freq[j],g.digit+1};
            at+=freq[j];
        }
        for (unsigned j=g.lo; j<g.hi; ++j) tmp[start[key(t,v[j],g.digit)]++]=v[j];
        memcpy(v+g.lo,tmp+g.lo,(g.hi-g.lo)*sizeof *v);
    }
    for (unsigned j=0; j<n; ++j) v[j].end=list+2+j;
    ok=true;
done:
    free(tmp); free(todo);
    return ok;
}

/* A group fits iff its precomputed width and outstanding closers fit.
 * Keep structural headers together; never re-layout a trial document. */
static unsigned keep(enum Token head) {
    switch (head) {
    case MODULE: case IF: case WHEN: case WHILE: return 1;
    case STRUCT: case ENUM: return 2;
    case FN: case FOR: return 3;
    case SPEC: case PROOF: case BODY: return 0;
    default: return UINT32_MAX;
    }
}

static bool reserve(Output *o, size_t need) {
    if (need>S1_MAX_BYTES+MAX_INDENT+1) return false;
    if (need<=o->cap) return true;
    size_t cap=need+need/2+128;
    char *p=realloc(o->text,cap);
    if (!p) return false;
    o->cap=cap; o->text=p;
    return true;
}

typedef struct { const Tree *t; Output *o; unsigned col; } Layout;
static bool group(Layout *w, unsigned head, unsigned indent, unsigned suffix) {
    const Node *n=w->t->nodes+head;
    Output *o=w->o;
    ++o->visits;
    bool list=n->flat!=n->len;
    bool fits=w->col+n->flat+suffix<=WIDTH;
    if (!reserve(o,o->size+n->len+2)) return false;
    if (list) o->text[o->size++]='(';
    memcpy(o->text+o->size,w->t->src+n->pos,n->len);
    o->size+=n->len;
    w->col+=n->len+list;
    if (!list) return true;
    unsigned prefix=keep(n->rule), next=indent<MAX_INDENT ? indent+2 : indent;
    unsigned pos=0;
    for (unsigned j=head+1; j<n->end;) {
        const Node *child=w->t->nodes+j;
        unsigned tail=child->end==n->end ? suffix+1 : 0;
        bool line=pos++>=prefix || w->col+1+child->flat+tail>WIDTH ||
                  (!fits && prefix==UINT32_MAX && child->flat>child->len);
        if (!reserve(o,o->size+next+1)) return false;
        if (line) {
            o->text[o->size++]='\n';
            memset(o->text+o->size,' ',next);
            o->size+=next;
            w->col=next;
        } else {
            o->text[o->size++]=' ';
            ++w->col;
        }
        if (!group(w,j,next,tail)) return false;
        j=child->end;
    }
    if (!reserve(o,o->size+1)) return false;
    o->text[o->size++]=')';
    ++w->col;
    return true;
}

bool canonical(Tree *t, Output *o) {
    o->size=o->scanned=o->visits=0;
    unsigned exports=2, imports=t->nodes[exports].end;
    if (!order(t,exports,o) || !order(t,imports,o)) return false;
    Layout w={t,o,0};
    if (!group(&w,0,0,0) || o->size>=S1_MAX_BYTES || !reserve(o,o->size+1)) return false;
    o->text[o->size++]='\n';
    return true;
}
