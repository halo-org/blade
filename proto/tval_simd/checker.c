#include "simd.h"
#include <setjmp.h>
#include <string.h>

/* Independent lane terms. IDs 1..128 denote distinct arbitrary input
 * lanes. Zero denotes undefined state, including uninitialized YMMs.
 * Ordered FP operators are uninterpreted: no reassociation, contraction
 * or NaN-sensitive operand swaps can be justified by the checker. */
enum { INPUTS=128, TERMS=2048, LEFT=SUM4+1, RIGHT };
typedef uint16_t Id;
typedef struct { Id op, a, b, k; } Term;
typedef Id Lanes[32];
typedef struct {
    const Program *mir;
    const Code *code;
    const Proof *proof;
    unsigned pc, cursor, count;
    Term terms[TERMS];
    Id index[2*TERMS];
    jmp_buf failed;
} State;
#define MUST(test) do { if (!(test)) longjmp(c->failed,1); } while (0)

static Id term(State *c, unsigned op, Id a, Id b, Id k) {
    MUST(a && b && (op!=FMA || k));
    if (op==OR && a>INPUTS && b>INPUTS) {
        Term l=c->terms[a], r=c->terms[b];
        if (l.op==LEFT && r.op==RIGHT && l.a==r.a && l.b+r.b==32)
            return term(c,ROL32,l.a,l.b,0);
    }
    unsigned h=op*157u + a*379u + b*739u + k*17u;
    for (;;) {
        Id *slot=&c->index[h++%(2*TERMS)];
        if (!*slot) {
            MUST(c->count+1<TERMS);
            *slot=++c->count;
            c->terms[*slot]=(Term){op,a,b,k};
            return *slot;
        }
        Term t=c->terms[*slot];
        if (t.op==op && t.a==a && t.b==b && t.k==k) return *slot;
    }
}
static void reference(State *c, Lanes m[4], unsigned n) {
    const Program *p=c->mir;
    for (unsigned i=0; i<p->arity; ++i)
        for (unsigned j=0; j<n; ++j) m[i][j]=1+32*i+j;
    for (unsigned i=0; i<p->count; ++i) {
        Inst t=p->ops[i];
        MUST(t.op<=SUM4 && t.d<4 && t.s<4);
        if (t.op>=EQ8 && t.op<=MAX8) MUST(p->elem==1);
        if (t.op>=FADD) MUST(p->elem==4);
        if (t.op==SUM4) {
            MUST(p->form==DOT && i+1==p->count && t.d==0);
            Id lo=term(c,FADD,m[0][0],m[0][2],0);
            Id hi=term(c,FADD,m[0][1],m[0][3],0);
            m[0][0]=term(c,FADD,lo,hi,0);
            continue;
        }
        for (unsigned j=0; j<n; ++j) {
            Id *d=&m[t.d][j], s=m[t.s][j];
            if (t.op==FMA) {
                MUST(t.k<4);
                *d=term(c,FMA,s,m[t.k][j],*d);
            } else if (t.op==ROL32) {
                MUST(t.k && t.k<32);
                *d=term(c,ROL32,*d,t.k,0);
            } else *d=term(c,t.op,*d,s,0);
        }
    }
}

static unsigned get(State *c) {
    MUST(c->pc<c->code->n);
    return c->code->bytes[c->pc++];
}
static void expect(State *c, unsigned byte) { MUST(get(c)==byte); }
typedef struct { unsigned map, pp, vex, v, opcode, mod, d, rm; } Ins;

/* Strict low-register SSE2/VEX decoder. No prefix overrides, high
 * vector registers, indirect control flow, or implicit memory ALU ops. */
static Ins decode(State *c, unsigned bytes) {
    unsigned b=get(c), ext=0, wide=0;
    Ins x={.map=1};
    if (b==0xc4 || b==0xc5) {
        x.vex=1;
        if (b==0xc4) {
            unsigned fields=get(c);
            MUST((fields&0xc0)==0xc0);
            ext=(fields&32) ? 0 : 8;
            x.map=fields&31;
            b=get(c);
            MUST(!(b&128));
        } else {
            b=get(c);
            MUST(b&128);
        }
        x.v=(~b>>3)&15;
        MUST(x.v<8);
        wide=(b>>2)&1;
        x.pp=b&3;
    } else {
        if (b==0x66 || b==0xf3) { x.pp=b==0x66 ? 1 : 2; b=get(c); }
        if (b==0x41) { ext=8; b=get(c); }
        MUST(b==15);
    }
    MUST(wide==(bytes==32));
    x.opcode=get(c);
    b=get(c);
    x.mod=b>>6; x.d=(b>>3)&7; x.rm=(b&7)+ext;
    return x;
}
static void execute(State *c, Lanes regs[8], unsigned bytes, unsigned n) {
    Ins x=decode(c,bytes);
    MUST(x.mod==3 && x.rm<8);
    unsigned e=c->mir->elem, op;
    if (x.map==2) {
        MUST(x.pp==1 && x.opcode==0xb8 && e==4);
        op=FMA;
    } else if (x.map==1 && x.pp==0) {
        MUST(e==4 && (x.opcode==0x58 || x.opcode==0x59));
        op=x.opcode==0x58 ? FADD : FMUL;
    } else {
        MUST(x.map==1 && x.pp==1);
        switch (x.opcode) {
        case 0xfc: MUST(e==1); op=ADD; break;
        case 0xf8: MUST(e==1); op=SUB; break;
        case 0xfe: MUST(e==4); op=ADD; break;
        case 0xfa: MUST(e==4); op=SUB; break;
        case 0xef: op=XOR; break;
        case 0xdb: op=AND; break;
        case 0xeb: op=OR; break;
        case 0x74: MUST(e==1); op=EQ8; break;
        case 0xda: MUST(e==1); op=MIN8; break;
        case 0xde: MUST(e==1); op=MAX8; break;
        case 0x70: {
            MUST(e==4 && n==4 && !x.v);
            unsigned order=get(c);
            Id tmp[4];
            for (unsigned i=0;i<4;++i) tmp[i]=regs[x.rm][order>>(2*i)&3];
            memcpy(regs[x.d],tmp,sizeof tmp);
            return;
        }
        case 0x72: {
            MUST(x.vex && e==4 && (x.d==2 || x.d==6));
            unsigned k=get(c);
            MUST(k && k<32);
            for (unsigned i=0;i<n;++i)
                regs[x.v][i]=term(c,x.d==2 ? RIGHT : LEFT,regs[x.rm][i],k,0);
            return;
        }
        default: longjmp(c->failed,1);
        }
    }
    for (unsigned i=0;i<n;++i) {
        Id a=regs[x.vex ? x.v : x.d][i], b=regs[x.rm][i];
        regs[x.d][i]=term(c,op,a,b,op==FMA ? regs[x.d][i] : 0);
    }
}

/* Each loop body is a self-contained simulation. The two scalar paths
 * use only lane zero; no shuffle or cross-lane read is permitted there.
 * Fixed 256-bit bodies reject 128-bit encodings (including VEX.L loss). */
static void body(State *c, unsigned bytes) {
    const Program *p=c->mir;
    unsigned n=bytes/p->elem;
    Lanes m[4]={{0}}, r[8]={{0}};
    reference(c,m,n);
    static const unsigned base[]={6,2,8,9};
    for (unsigned i=0; i<p->arity; ++i) {
        if (bytes==1) {
            if (i>=2) expect(c,0x41);
            expect(c,15); expect(c,0xb6); expect(c,base[i]&7);
        }
        Ins x=decode(c,bytes);
        MUST(x.map==1 && !x.v && x.mod==(bytes==1 ? 3u : 0u));
        MUST(x.rm==(bytes==1 ? 0u : base[i]));
        MUST(bytes<16 ? (x.pp==1 && x.opcode==0x6e) : (x.pp==2 && x.opcode==0x6f));
        for (unsigned j=0;j<n;++j) r[x.d][j]=1+32*i+j;
    }
    unsigned pc=c->proof->bytes[c->cursor] + 256*c->proof->bytes[c->cursor+1];
    c->cursor+=2;
    while (c->pc<pc) execute(c,r,bytes,n);
    MUST(c->pc==pc);
    if (p->form==MASK) {
        Ins x=decode(c,bytes);
        MUST(x.map==1 && x.pp==1 && !x.v && x.opcode==0xd7 && x.mod==3 && !x.d && x.rm<8);
        for (unsigned j=0;j<n;++j) MUST(m[0][j]==r[x.rm][j]);
        expect(c,0xc1); expect(c,0xe0); expect(c,p->shift);
        return;
    }
    unsigned stores=p->form==QUARTER ? 4 : 1;
    for (unsigned i=0; i<stores; ++i) {
        Ins x=decode(c,bytes);
        MUST(x.map==1 && !x.v);
        if (bytes<16 || p->form==DOT) {
            MUST(x.pp==1 && x.opcode==0x7e);
            if (bytes==1) {
                MUST(x.mod==3 && !x.rm);
                expect(c,0x88); expect(c,0x07);
            } else MUST(!x.mod && x.rm==7);
        } else {
            MUST(x.pp==2 && x.opcode==0x7f && x.rm==7 && x.mod==(i!=0));
            if (i) expect(c,i*bytes);
        }
        for (unsigned j=0;j<(p->form==DOT ? 1:n);++j)
            MUST(m[i][j] && m[i][j]==r[x.d][j]);
    }
}

static unsigned branch(State *c, unsigned cc) {
    if (cc) { expect(c,15); expect(c,cc); } else expect(c,0xe9);
    uint32_t offset=0;
    for (unsigned i=0;i<32;i+=8) offset|=get(c)<<i;
    unsigned target=c->pc+offset;
    MUST(target<c->code->n);
    return target;
}
/* At each cut RCX is the number of remaining elements. Every pointer
 * advances by exactly the bytes consumed. A guard dominates every body,
 * so a back edge cannot wrap the count or consume a partial vector. */
static void iteration(State *c, unsigned bytes, unsigned head) {
    body(c,bytes);
    static const unsigned reg[]={7,6,2,8,9};
    for (unsigned i=0;i<=c->mir->arity;++i) {
        expect(c,reg[i]<8 ? 0x48 : 0x49); expect(c,0x83);
        expect(c,0xc0+(reg[i]&7)); expect(c,bytes);
    }
    expect(c,0x48); expect(c,0x83); expect(c,0xe9); expect(c,bytes/c->mir->elem);
    MUST(branch(c,0)==head);
}
static unsigned empty(State *c) {
    expect(c,0x48); expect(c,0x85); expect(c,0xc9);
    return branch(c,0x84);
}
static void replay(State *c) {
    const Program *p=c->mir;
    MUST(p->arity && p->arity<=4 && p->count<=16 && p->form<=QUARTER);
    MUST((p->width==16 || p->width==32) && (p->elem==1 || p->elem==4));
    MUST(c->proof->size==(p->form==MAP ? 6u : 2u));
    if (p->form==MAP) {
        unsigned done=empty(c);
        expect(c,0x40); expect(c,0xf6); expect(c,0xc7); expect(c,p->width-1);
        unsigned main=branch(c,0x84);
        iteration(c,p->elem,0);
        MUST(c->pc==main);
        expect(c,0x48); expect(c,0x83); expect(c,0xf9); expect(c,p->width/p->elem);
        unsigned tail=branch(c,0x82);
        iteration(c,p->width,main);
        MUST(c->pc==tail && empty(c)==done);
        iteration(c,p->elem,tail);
        MUST(c->pc==done);
    } else {
        if (p->form==MASK) MUST(p->elem==1 && p->shift<32);
        if (p->form==QUARTER) MUST(p->width==32 && p->elem==4 && p->arity==4);
        if (p->form==DOT) MUST(p->width==16 && p->elem==4);
        body(c,p->width);
    }
    if (p->width==32) { expect(c,0xc5); expect(c,0xf8); expect(c,0x77); }
    if (p->form!=MASK) { expect(c,0x31); expect(c,0xc0); }
    expect(c,0xc3);
    MUST(c->pc==c->code->n && c->cursor==c->proof->size);
}
int check(const Program *p, const Code *code, const Proof *proof) {
    if (!p || !code || !proof || code->n>sizeof code->bytes) return 0;
    State c;
    c.mir=p; c.code=code; c.proof=proof; c.pc=c.cursor=0; c.count=INPUTS;
    memset(c.index,0,sizeof c.index);
    if (setjmp(c.failed)) return 0;
    replay(&c);
    return 1;
}
