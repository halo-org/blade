#include "simd.h"
#include <string.h>

/* An untrusted, low-register code generator. The checker never calls
 * the encoder or compares against regenerated machine code. */
static void push(Code *code, unsigned x) {
    if (code->n < sizeof code->bytes) code->bytes[code->n] = (uint8_t)x;
    ++code->n;
}
#define BYTES(...) do { const uint8_t seq[] = {__VA_ARGS__}; \
    for (size_t i = 0; i < sizeof seq; ++i) push(code,seq[i]); } while (0)
static size_t jump(Code *code, unsigned cond) {
    if (cond) { BYTES(0x0f,cond); } else push(code,0xe9);
    size_t at = code->n;
    BYTES(0,0,0,0);
    return at;
}
static void patch(Code *code, size_t at, size_t target) {
    uint32_t delta = (uint32_t)(target-at-4);
    if (at+4 <= sizeof code->bytes) memcpy(code->bytes+at,&delta,4);
}
static void arithmetic(Code *code, unsigned width, Inst ins) {
    unsigned d=ins.d, s=ins.s, mod=0xc0+8*d+s;
    if (ins.op == ROL32) {
        /* Temporary ymm4 is not part of the MIR state. */
        BYTES(0xc5,0xdd,0x72,0xf0+d,ins.k);
        BYTES(0xc5,0xfd-8*d,0x72,0xd0+d,32-ins.k);
        BYTES(0xc5,0xdd,0xeb,0xc0+9*d);
    } else if (ins.op == SUM4) {
        BYTES(0x66,0x0f,0x70,0xd0,0x4e, 0x0f,0x58,0xc2);
        BYTES(0x66,0x0f,0x70,0xd0,0xb1, 0x0f,0x58,0xc2);
    } else if (ins.op == FMA) {
        BYTES(0xc4,0xe2,(width==32 ? 0x7d : 0x79)-8*s,0xb8,0xc0+8*d+ins.k);
    } else {
        static const uint8_t op[]={0xfc,0xf8,0xef,0xdb,0xeb,0x74,0xda,0xde,0x58,0x59};
        unsigned opcode=op[ins.op];
        int fp=ins.op==FADD || ins.op==FMUL;
        if (width==32) { BYTES(0xc5,0xfc-8*d+!fp); }
        else { if (!fp) push(code,0x66); push(code,0x0f); }
        BYTES(opcode,mod);
    }
}
static void body(Code *code, const Program *p, unsigned width) {
    const unsigned base[]={6,2,8,9};
    for (unsigned i=0; i<p->arity; ++i) {
        unsigned m=8*i+(base[i]&7);
        if (width==1) {
            if (i>=2) push(code,0x41);
            BYTES(0x0f,0xb6,base[i]&7, 0x66,0x0f,0x6e,0xc0+8*i);
        } else if (width==32) {
            if (i>=2) { BYTES(0xc4,0xc1,0x7e); } else { BYTES(0xc5,0xfe); }
            BYTES(0x6f,m);
        } else {
            push(code,width==4 ? 0x66 : 0xf3);
            if (i>=2) push(code,0x41);
            BYTES(0x0f,width==4 ? 0x6e : 0x6f,m);
        }
    }
    for (unsigned i=0; i<p->count; ++i) {
        Inst ins=p->ops[i];
        if (p->elem==4 && (ins.op==ADD || ins.op==SUB)) {
            if (width==32) { BYTES(0xc5,0xfd-8*ins.d); } else { BYTES(0x66,0x0f); }
            BYTES(ins.op==ADD ? 0xfe : 0xfa,0xc0+8*ins.d+ins.s);
        } else arithmetic(code,width,ins);
    }
    if (p->form==MASK) {
        if (width==32) { BYTES(0xc5,0xfd); } else { BYTES(0x66,0x0f); }
        BYTES(0xd7,0xc0,0xc1,0xe0,p->shift);
    } else if (width==1) {
        BYTES(0x66,0x0f,0x7e,0xc0,0x88,0x07);
    } else if (width==4 || p->form==DOT) {
        BYTES(0x66,0x0f,0x7e,0x07);
    } else if (width==16) {
        BYTES(0xf3,0x0f,0x7f,0x07);
    } else {
        BYTES(0xc5,0xfe,0x7f,0x07);
        if (p->form==QUARTER) for (unsigned i=1; i<4; ++i) {
            BYTES(0xc5,0xfe,0x7f,0x47+8*i,32*i);
        }
    }
}
static void advance(Code *code, const Program *p, unsigned bytes) {
    const unsigned reg[]={7,6,2,8,9};
    for (unsigned i=0; i<=p->arity; ++i) {
        BYTES(reg[i]<8 ? 0x48 : 0x49,0x83,0xc0+(reg[i]&7),bytes);
    }
    BYTES(0x48,0x83,0xe9,bytes/p->elem);
}
int emit(const Program *p, Code *code) {
    if (!p || !code || !p->elem || p->arity>4 || p->count>16) return 0;
    for (unsigned i=0; i<p->count; ++i) if (p->ops[i].op>SUM4) return 0;
    code->n=0;
    if (p->form==MAP) {
        BYTES(0x48,0x85,0xc9);
        size_t empty=jump(code,0x84);
        BYTES(0x40,0xf6,0xc7,p->width-1);
        size_t aligned=jump(code,0x84);
        body(code,p,p->elem); advance(code,p,p->elem);
        patch(code,jump(code,0),0);
        size_t loop=code->n;
        patch(code,aligned,loop);
        BYTES(0x48,0x83,0xf9,p->width/p->elem);
        size_t short_block=jump(code,0x82);
        body(code,p,p->width); advance(code,p,p->width);
        patch(code,jump(code,0),loop);
        size_t tail=code->n;
        patch(code,short_block,tail);
        BYTES(0x48,0x85,0xc9);
        size_t done=jump(code,0x84);
        body(code,p,p->elem); advance(code,p,p->elem);
        patch(code,jump(code,0),tail);
        patch(code,empty,code->n); patch(code,done,code->n);
    } else body(code,p,p->width);
    if (p->width==32) { BYTES(0xc5,0xf8,0x77); }
    if (p->form!=MASK) { BYTES(0x31,0xc0); }
    push(code,0xc3);
    return code->n<=sizeof code->bytes;
}
