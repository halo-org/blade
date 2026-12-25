/* T29-style structured lowering for tests. Temporaries have private locals;
   block arguments move in parallel by staging every source on the stack. */
#include "examples.h"
#include <stdlib.h>
#include <string.h>
typedef struct { uint8_t data[BINARY]; size_t n; } Buffer;
static void put(Buffer *b, unsigned x) {
    if (b->n>=BINARY || x>255) abort();
    b->data[b->n++]=(uint8_t)x;
}
static void uleb(Buffer *b, unsigned x) {
    do { put(b,(x&127)|(x>127?128:0)); x>>=7; } while (x);
}
static void sleb(Buffer *b, int64_t x) {
    for (;;) {
        unsigned byte=x&127;
        x>>=7;
        if ((!x && !(byte&64)) || (x==-1 && (byte&64))) { put(b,byte); return; }
        put(b,byte|128);
    }
}
static void bytes(Buffer *b, const uint8_t *p, size_t n) {
    for (size_t i=0; i<n; ++i) put(b,p[i]);
}
static void section(Buffer *b, unsigned id, const Buffer *s) {
    put(b,id); uleb(b,s->n); bytes(b,s->data,s->n);
}
static void get(Buffer *f, unsigned id) { put(f,GET); uleb(f,id-1); }
static unsigned type(unsigned op) {
    if (op==CONST64 || op==DIVS64 || op==DIVU64) return I64;
    if (op==VLOAD || op==ADD4) return V128;
    return I32;
}
void compile(const Mir *m, const Layout *layout, Binary *out) {
    Buffer wasm={0}, s={0}, f={0};
    bytes(&wasm,(const uint8_t*)"\0asm\1\0\0\0",8);
    put(&s,1); put(&s,0x60); uleb(&s,m->args);
    for (unsigned j=0; j<m->args; ++j) put(&s,m->type[j]);
    put(&s,1); put(&s,m->result); section(&wasm,1,&s);
    section(&wasm,3,&(Buffer){{1,0},2});
    section(&wasm,5,&(Buffer){{1,1,1,1},4});
    section(&wasm,7,&(Buffer){{2,3,'r','u','n',0,0,6,'m','e','m','o','r','y',2,0},16});
    if (m->n+m->slots>LOCALS) abort();
    uleb(&f,m->n+m->slots-m->args);
    for (unsigned i=m->args; i<m->slots; ++i) { put(&f,1); put(&f,m->type[i]); }
    for (unsigned i=0; i<m->n; ++i) { put(&f,1); put(&f,type(m->row[i].op)); }
    for (unsigned b=0; b<m->nb; ++b) {
        const Basic *block=&m->block[b];
        for (unsigned k=0; k<6 && layout->prefix[b][k]; ++k) {
            unsigned op=layout->prefix[b][k];
            put(&f,op);
            if (op!=END) put(&f,VOID);
        }
        for (unsigned j=block->first; j<block->first+block->count; ++j) {
            Row row=m->row[j];
            if (row.a) get(&f,row.a);
            if (row.b) get(&f,row.b);
            out->row[j]=f.n;
            unsigned op=row.op;
            if (op>=SIMD) { put(&f,0xfd); uleb(&f,op-SIMD); }
            else put(&f,op);
            if (op==CONST) sleb(&f,(int32_t)row.imm);
            if (op==CONST64) sleb(&f,(int64_t)row.imm);
            if (op==LOAD32 || op==LOAD8 || op==STORE32 || op==VLOAD || op==VSTORE) {
                put(&f,0); uleb(&f,row.imm);
            }
            if (op!=STORE32 && op!=VSTORE) { put(&f,SET); uleb(&f,m->slots+j); }
        }
        if (block->term!=RET) {
            for (unsigned j=0; j<m->slots; ++j) if (block->out[j]!=j+1) get(&f,block->out[j]);
            for (unsigned j=m->slots; j--;) if (block->out[j]!=j+1) { put(&f,SET); uleb(&f,j); }
        }
        if (block->term!=BR) get(&f,block->arg);
        out->term[b]=f.n;
        put(&f,block->term);
        if (block->term!=RET) uleb(&f,layout->depth[b]);
    }
    put(&f,END);
    s.n=0; put(&s,1); uleb(&s,f.n); bytes(&s,f.data,f.n);
    section(&wasm,10,&s);
    out->n=wasm.n;
    memcpy(out->data,wasm.data,wasm.n);
    for (unsigned i=0; i<m->n; ++i) out->row[i]+=wasm.n-f.n;
    for (unsigned i=0; i<m->nb; ++i) out->term[i]+=wasm.n-f.n;
}
