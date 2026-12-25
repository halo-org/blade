#include "examples.h"
#include <stdlib.h>
#include <string.h>

static Mir *m;
static Layout *layout;
static Basic *cur;
static void signature(unsigned args, unsigned locals, unsigned type) {
    m->args=args; m->slots=args+locals; m->result=type;
    for (unsigned j=0; j<m->slots; ++j) {
        m->type[j]=type;
        m->pre[j].hi=type==I32 ? UINT32_MAX : UINT64_MAX;
    }
}
static void begin(unsigned end, unsigned first, unsigned second) {
    unsigned b=m->nb++;
    cur=&m->block[b];
    cur->first=m->n;
    for (unsigned j=0; j<m->slots; ++j) {
        cur->out[j]=j+1;
        cur->inv[j]=m->pre[j];
    }
    for (unsigned i=0; i<end; ++i) layout->prefix[b][i]=END;
    layout->prefix[b][end]=first;
    layout->prefix[b][end+1]=second;
}
static unsigned row(unsigned op, unsigned a, unsigned b, uint64_t k) {
    if (m->n>=ROWS) abort();
    m->row[m->n++]=(Row){op,a,b,k};
    cur->count++;
    return m->slots+m->n;
}
static unsigned lit(unsigned k) { return row(CONST,0,0,k); }
static unsigned bin(unsigned op, unsigned a, unsigned b) { return row(op,a,b,0); }
static void jump(unsigned cond, unsigned yes, unsigned no, unsigned depth) {
    cur->term=cond ? BR_IF : BR;
    cur->arg=cond; cur->yes=yes; cur->no=no;
    layout->depth[m->nb-1]=depth;
}
static void ret(unsigned id) { cur->term=RET; cur->arg=id; }

static void fib(void) {
    signature(1,2,I32);
    m->pre[0].hi=46;
    begin(0,BLOCK,0);
    cur->out[2]=lit(1);
    jump(0,1,0,0);
    begin(1,BLOCK,LOOP);
    jump(bin(EQZ,1,0),3,2,1);
    begin(0,0,0);
    cur->inv[0].lo=1;
    cur->out[0]=bin(SUB,1,lit(1));
    cur->out[1]=3;
    cur->out[2]=bin(ADD,2,3);
    jump(0,1,0,0);
    begin(2,0,0);
    ret(2);
}

/* Partition eight u32 cells around the supplied pivot. The split guard
   makes the memory argument independent of relational interval facts. */
static void partition(void) {
    signature(1,2,I32);
    m->pre[1].hi=m->pre[2].hi=8;
    begin(0,BLOCK,LOOP);
    jump(bin(GEU,2,lit(8)),5,1,1);
    begin(0,0,0);
    cur->inv[1].hi=7;
    jump(bin(GEU,3,lit(8)),5,2,1);
    begin(0,BLOCK,0);
    cur->inv[1].hi=cur->inv[2].hi=7;
    unsigned addr=bin(MUL,2,lit(4));
    jump(bin(GEU,row(LOAD32,addr,0,0),1),4,3,0);
    begin(0,BLOCK,0);
    cur->inv[1].hi=cur->inv[2].hi=7;
    unsigned stride=lit(4);
    unsigned i=bin(MUL,2,stride), j=bin(MUL,3,stride);
    unsigned left=row(LOAD32,i,0,0), right=row(LOAD32,j,0,0);
    row(STORE32,i,right,0);
    row(STORE32,j,left,0);
    cur->out[2]=bin(ADD,3,lit(1));
    jump(0,4,0,0);
    begin(2,0,0);
    cur->inv[1].hi=7;
    cur->out[1]=bin(ADD,2,lit(1));
    jump(0,0,0,0);
    begin(2,0,0);
    ret(3);
}

static void length(void) {
    signature(1,1,I32);
    m->pre[0].hi=PAGE-64; m->pre[1].hi=64;
    begin(0,BLOCK,LOOP);
    jump(bin(GEU,2,lit(64)),3,1,1);
    begin(0,0,0);
    cur->inv[1].hi=63;
    unsigned ch=row(LOAD8,bin(ADD,1,2),0,0);
    jump(bin(EQZ,ch,0),3,2,1);
    begin(0,0,0);
    cur->inv[1].hi=63;
    cur->out[1]=bin(ADD,2,lit(1));
    jump(0,0,0,0);
    begin(2,0,0);
    ret(2);
}

static void division(unsigned op) {
    signature(2,0,op>=DIVS64 ? I64 : I32);
    if (op==DIVS) {
        m->pre[0].hi=INT32_MAX;
        begin(0,BLOCK,0);
        jump(bin(EQZ,2,0),2,1,0);
        begin(0,0,0);
        cur->inv[1].lo=1;
        ret(bin(DIVS,1,2));
        begin(1,0,0);
        ret(lit(0));
    } else {
        m->pre[1].lo=1;
        if (op==DIVS64) m->pre[1].hi=INT64_MAX;
        begin(0,0,0);
        ret(bin(op,1,2));
    }
}

const char *example(unsigned id, Mir *mir, Layout *l) {
    static const char *const names[EXAMPLES]={"fib","partition","sha256_mix","strlen64",
        "add4","divs32","divs64","divu32","divu64","swap","guarded","masked"};
    memset(mir,0,sizeof(*mir)); memset(l,0,sizeof(*l)); m=mir; layout=l;
    switch (id) {
    case 0: fib(); break;
    case 1: partition(); break;
    case 2: {
        signature(1,0,I32); begin(0,0,0);
        unsigned a=bin(ROTR,1,lit(2)), b=bin(ROTR,1,lit(13)), c=bin(ROTR,1,lit(22));
        ret(bin(XOR32,bin(XOR32,a,b),c));
        break;
    }
    case 3: length(); break;
    case 4: {
        signature(3,0,I32);
        for (unsigned i=0; i<3; ++i) m->pre[i].hi=PAGE-16;
        begin(0,0,0);
        unsigned x=row(VLOAD,2,0,0), y=row(VLOAD,3,0,0);
        row(VSTORE,1,bin(ADD4,x,y),0);
        ret(1);
        break;
    }
    case 5: division(DIVS); break;
    case 6: division(DIVS64); break;
    case 7: division(DIVU); break;
    case 8: division(DIVU64); break;
    case 9: {
        signature(2,0,I32);
        m->pre[0].hi=m->pre[1].hi=PAGE-4;
        begin(0,0,0);
        unsigned x=row(LOAD32,1,0,0), y=row(LOAD32,2,0,0);
        row(STORE32,1,y,0); row(STORE32,2,x,0);
        ret(row(LOAD32,1,0,0));
        break;
    }
    case 10:
        signature(1,0,I32);
        begin(0,BLOCK,0);
        jump(bin(GEU,1,lit(PAGE-3)),2,1,0);
        begin(0,0,0);
        cur->inv[0].hi=PAGE-4;
        ret(row(LOAD32,1,0,0));
        begin(1,0,0);
        ret(lit(0));
        break;
    case 11:
        signature(1,0,I32); begin(0,0,0);
        ret(row(LOAD32,bin(MUL,bin(AND32,1,lit(15)),lit(4)),0,128));
        break;
    default: abort();
    }
    return names[id];
}
