#include "nf.h"

/* Accept only Blade's canonical, direct-call integer emission profile.
   RBP/RSP are private to prologues, spills and epilogues. R15 is a
   dedicated bump cursor. As for MIR, data loads and divisions must be
   proved defined/nonfaulting separately. No instruction may be skipped
   by the decoder, even in unreachable blocks. */
static uint32_t le32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}

static int64_t signed32(uint32_t x) {
    return x<0x80000000u ? x : (int64_t)x-INT64_C(4294967296);
}

static int data_reg(unsigned x) { return x!=SP && x!=BP; }

static Error body(Function *f, const uint8_t *b, const Span *spans, unsigned n,
                  unsigned start, unsigned end) {
    /* Local byte offsets are translated only after all boundaries are known. */
    uint8_t index[BYTES]={0};
    unsigned pc=0;
    while (pc<end) {
        if (f->n>=OPS-2) return BAD_CODE;
        index[pc]=(uint8_t)f->n;
        Inst *a=&f->code[f->n++];
        unsigned op=b[pc++];
        if (op==0x90) continue;
        if (op==0x74 || op==0x75 || op==0xeb) {
            if (pc==end || b[pc]>=128) return NONDECREASING;
            a->op=op==0xeb ? JUMP : BRANCH;
            a->imm=pc+1+b[pc];
            ++pc;
            continue;
        }
        if (op==0xe8) {
            if (end-pc<4) return BAD_CODE;
            int64_t dest=(int64_t)start+pc+4+signed32(le32(b+pc));
            unsigned k=0;
            while (k<n && spans[k].start!=dest) ++k;
            if (k==n) return BAD_CALL;
            *a=(Inst){CALL,0,0,0,k};
            pc+=4;
            continue;
        }
        if (op==0x4d && end-pc>=6 && b[pc]==0x8d && b[pc+1]==0xbf) {
            /* lea r15,[r15+imm32] */
            uint32_t request=le32(b+pc+2);
            if (request>INT32_MAX) return BAD_CODE;
            *a=(Inst){ALLOC,0,0,0,request};
            pc+=6;
            continue;
        }
        if (op!=0x48 || end-pc<2) return BAD_CODE;
        op=b[pc++];
        unsigned mr=b[pc++];
        if (op==0x0f && (mr==0x44 || mr==0x45)) {
            if (pc==end) return BAD_CODE;
            op=256; /* sentinel outside the opcode byte range */
            mr=b[pc++];
        }
        unsigned reg=(mr>>3)&7, rm=mr&7;
        if (mr<0xc0) {
            if (pc==end || !data_reg(reg)) return BAD_CODE;
            unsigned extra=b[pc++];
            if ((mr&0xc7)==0x45 && (op==0x89 || op==0x8b)) {
                /* [rbp-disp8], aligned and below the saved RBP. */
                if (extra<128 || extra%8) return BAD_FRAME;
                *a=(Inst){op==0x89 ? SPILL : RESTORE,reg,0,0,(256-extra)/8-1};
            } else if ((mr&0xc7)==4 && op==0x8b) {
                unsigned base=extra&7, ix=(extra>>3)&7;
                if ((extra>>6)!=3 || !data_reg(base) || !data_reg(ix)) return BAD_CODE;
                *a=(Inst){LOAD,reg,base,ix,0};
            } else return BAD_CODE;
            continue;
        }
        if (!data_reg(rm) || !data_reg(reg)) return BAD_FRAME;
        switch (op) {
        case 0x89: *a=(Inst){COPY,rm,reg,0,0}; break;
        case 0x8b: *a=(Inst){COPY,reg,rm,0,0}; break;
        case 0x31: *a=(Inst){rm==reg ? ZERO : BIN,rm,reg,0,0}; break;
        case 0x01: case 0x21: case 0x09: case 0x29: *a=(Inst){BIN,rm,reg,0,0}; break;
        case 0x39: case 0x85: *a=(Inst){COMPARE,rm,reg,0,0}; break;
        case 256: *a=(Inst){SELECT,reg,rm,0,0}; break;
        case 0xf7:
            if (reg!=6 && reg!=7) return BAD_CODE;
            *a=(Inst){DIVIDE,0,rm,0,0};
            break;
        default: return BAD_CODE;
        }
    }
    index[end]=(uint8_t)f->n;
    for (unsigned i=3; i<f->n; ++i) {
        Inst *a=&f->code[i];
        if (a->op!=BRANCH && a->op!=JUMP) continue;
        if (a->imm>end || !index[a->imm]) return BAD_CODE;
        a->imm=index[a->imm];
    }
    f->n+=2; /* leave; ret */
    f->code[f->n-1].op=RETURN;
    return OK;
}

Error decode(const uint8_t *text, size_t len, const Span *spans, size_t n, Program *p) {
    if (!text || !spans || !p || !n || n>FN || len>FN*BYTES) return BAD_CODE;
    *p=(Program){.n=(unsigned)n};
    unsigned off=0;
    for (unsigned i=0; i<n; ++i) {
        Span s=spans[i];
        if (s.secret & ((1u<<SP)|(1u<<BP)|(1u<<R15))) return BAD_FRAME;
        if (s.start!=off || s.length<10 || s.length>BYTES || s.length>len-off) return BAD_CODE;
        const uint8_t *b=text+off;
        if (b[0]!=0x55 || b[1]!=0x48 || b[2]!=0x89 || b[3]!=0xe5 ||
            b[4]!=0x48 || b[5]!=0x83 || b[6]!=0xec || b[7]>=128 || b[7]%8 ||
            b[s.length-2]!=0xc9 || b[s.length-1]!=0xc3) return BAD_FRAME;
        Function *f=&p->fn[i];
        f->n=3;
        f->code[2]=(Inst){LITERAL,FLAGS,0,0,0}; /* public SUB flags */
        f->locals=b[7];
        f->secret=s.secret;
        Error e=body(f,b+8,spans,(unsigned)n,off+8,s.length-10);
        if (e) return e;
        off+=s.length;
    }
    return off==len ? OK : BAD_CODE;
}
