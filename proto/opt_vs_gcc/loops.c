#include "compiler.h"

/* T48: discharge affine access guards from actual byte ranges. Regions are
   offsets in the generated ELF's private mapping, not alias hints. */
Loop program(Work w, unsigned n) {
    unsigned bytes = n * (w == DOT ? 4 : w == QUICK ? 8 : 1);
    unsigned out = w == SCAN || w == DOT ? bytes : 0;
    return (Loop){w,n,bytes + out + (w == SHA ? 64 : 0),{0,bytes},{bytes,out}};
}

static unsigned category(unsigned c) {
    if (c == ' ' || (9 <= c && c <= 13)) return 1;
    if (c == '(' || c == ')' || c == '[' || c == ']' || c == '{' || c == '}') return 2;
    if (c == ',' || c == ':' || c == ';') return 4;
    return c == '"' ? 8 : 0;
}

/* Factor byte tests into two pairs of 16-entry shuffle tables. Validate
   the synthesized lowering on every byte, including non-ASCII values. */
static bool factor(Plan *p) {
    for (unsigned c = 0; c < 256; ++c) {
        unsigned row = c >> 4, part = row == 2;
        p->lo[part][c&15] |= category(c);
        p->hi[part][row] |= category(c);
    }
    for (unsigned c = 0; c < 256; ++c) {
        unsigned value = 0;
        for (int i = 0; i < 2; ++i) value |= p->lo[i][c&15] & p->hi[i][c>>4];
        if (category(c) != value) return false;
    }
    return true;
}

/* T28 lane certificate: each vector accumulator must receive the exact
   same ordered products as its scalar recurrence, without reassociation. */
bool same_lanes(const Plan *p) {
    unsigned lanes = p->avx2 ? 8 : 4;
    if (p->step != 32 || p->chunks != 32/lanes) return false;
    for (unsigned v = 0; v < p->chunks; ++v) {
        if (p->offset[v] % 4 || p->offset[v] >= 128) return false;
        for (unsigned j = 0; j < lanes; ++j)
            if (p->offset[v]/4 + j != v*lanes + j) return false;
    }
    return true;
}

bool schedule(Loop loop, bool avx2, Plan *p) {
    if ((unsigned)loop.op >= WORKLOADS || !loop.n || loop.memory > INT32_MAX) return false;
    Loop canonical = program(loop.op,loop.n);
    uint64_t width = loop.op == DOT ? 4 : loop.op == QUICK ? 8 : 1;
    uint64_t bytes = width * loop.n;
    if (bytes > INT32_MAX || loop.x.offset != 0 || loop.x.bytes != bytes ||
        loop.y.offset != bytes || loop.y.bytes != canonical.y.bytes ||
        loop.memory != canonical.memory) return false;
    unsigned lanes = avx2 ? 32 : 16;
    unsigned stride = loop.op == SCAN ? lanes : loop.op == DOT ? 32 : loop.op == SHA ? 64 : 1;
    if (loop.n % stride) return false;
    *p = (Plan){.ir=loop,.step=stride,.guards=loop.y.bytes ? 2 : 1,.avx2=avx2};
    if (loop.op == SCAN) return factor(p);
    if (loop.op == DOT) {
        p->chunks = 128 / lanes;
        for (unsigned i = 0; i < p->chunks; ++i) p->offset[i] = i*lanes;
        return same_lanes(p);
    }
    return true;
}

static void table(Code *g, const uint8_t data[16], int dst) {
    XCode *c = &g->x;
    XLabel *past = label(g), *t = label(g);
    jump(c,X_JMP,past);
    bind(c,t);
    x_bytes(c,data,16);
    bind(c,past);
    x_form(c,0x65a,256,dst,128,xip(t,0),0,0,0); /* vbroadcasti128 */
}

/* SSE2 lacks byte lookup. Group equalities by category, then mask each
   group's disjunction once. All PCMPEQB memory operands are aligned. */
static void classify_sse2(Code *g, const Plan *p) {
    XCode *c = &g->x;
    XLabel *data = label(g), *start = label(g), *loop = label(g);
    jump(c,X_JMP,start);
    align_code(c,16);
    bind(c,data);
    uint8_t splat[16];
    for (unsigned flag = 1; flag <= 8; flag <<= 1) {
        for (int ch = 0; ch < 256; ++ch) if (category(ch) == flag) {
            memset(splat,ch,16);
            x_bytes(c,splat,16);
        }
        memset(splat,flag,16);
        x_bytes(c,splat,16);
    }
    bind(c,start);
    lit(c,AX,0);
    bind(c,loop);
    x_vec(c,XV_MOVDQA,0,0,0,xs(R15,AX,1,0),0);
    x_vec(c,XV_PXOR,0,1,1,xr(1),0);
    int off = 0;
    for (unsigned flag = 1; flag <= 8; flag <<= 1) {
        x_vec(c,XV_PXOR,0,2,2,xr(2),0);
        for (int ch = 0; ch < 256; ++ch) if (category(ch) == flag) {
            x_vec(c,XV_MOVDQA,0,3,0,xr(0),0);
            x_vec(c,XV_PCMPEQB,0,3,3,xip(data,off),0);
            x_vec(c,XV_POR,0,2,2,xr(3),0);
            off += 16;
        }
        x_vec(c,XV_PAND,0,2,2,xip(data,off),0);
        x_vec(c,XV_POR,0,1,1,xr(2),0);
        off += 16;
    }
    x_vec(c,XV_MOVDQA_ST,0,1,0,xs(R15,AX,1,p->ir.y.offset),0);
    imm(c,X_ADD,AX,p->step);
    imm(c,X_CMP,AX,p->ir.n);
    jump(c,X_B,loop);
}

static void classify(Code *g, const Plan *p) {
    XCode *c = &g->x;
    const int vl = 256;
    uint8_t mask[16];
    memset(mask,15,16);
    table(g,mask,0);
    for (int k = 0; k < 2; ++k) {
        table(g,p->lo[k],1+2*k);
        table(g,p->hi[k],2+2*k);
    }
    XLabel *again = label(g);
    lit(c,AX,0);
    align_code(c,16);
    bind(c,again);
    x_vec(c,XV_MOVDQA,vl,5,0,xs(R15,AX,1,0),0);
    x_vshift(c,XV_PSRLW,vl,6,5,4);
    x_vec(c,XV_PAND,vl,5,5,xr(0),0);
    x_vec(c,XV_PAND,vl,6,6,xr(0),0);
    for (int k = 0; k < 2; ++k) {
        x_vec(c,XV_VPSHUFB,vl,7+2*k,1+2*k,xr(5),0);
        x_vec(c,XV_VPSHUFB,vl,8+2*k,2+2*k,xr(6),0);
        x_vec(c,XV_PAND,vl,7+2*k,7+2*k,xr(8+2*k),0);
    }
    x_vec(c,XV_POR,vl,7,7,xr(9),0);
    x_vec(c,XV_MOVDQA_ST,vl,7,0,xs(R15,AX,1,p->ir.y.offset),0);
    imm(c,X_ADD,AX,p->step);
    imm(c,X_CMP,AX,p->ir.n);
    jump(c,X_B,again);
}

static void dot(Code *g, const Plan *p) {
    XCode *c = &g->x;
    int vl = p->avx2 ? 256 : 0, width = vl ? 32 : 16;
    int sums = p->chunks;
    for (int i = 0; i < sums; ++i) x_vec(c,XV_XORPS,vl,i,i,xr(i),0);
    XLabel *again = label(g);
    lit(c,AX,0);
    align_code(c,16);
    bind(c,again);
    if (p->ir.x.bytes > 2048) {
        x_lea(c,64,CX,xm(AX,2048));
        imm(c,X_CMP,CX,p->ir.x.bytes);
        x_cmov(c,X_AE,64,CX,xr(AX));
        for (int i = 0; i < 128; i += 64) {
            x_form(c,0x118,0,1,8,xs(R15,CX,1,i),-1,0,0);
            x_form(c,0x118,0,1,8,xs(R15,CX,1,i+p->ir.y.offset),-1,0,0);
        }
    }
    for (int i = 0; i < sums; ++i) {
        x_vec(c,XV_MOVAPS,vl,8,0,xs(R15,AX,1,p->offset[i]),0);
        x_vec(c,XV_MULPS,vl,8,8,xs(R15,AX,1,p->offset[i]+p->ir.y.offset),0);
        x_vec(c,XV_ADDPS,vl,i,i,xr(8),0);
    }
    imm(c,X_ADD,AX,p->step*4);
    imm(c,X_CMP,AX,p->ir.x.bytes);
    jump(c,X_B,again);
    /* Reduce in strictly increasing scalar order. */
    for (int i = 0; i < sums; ++i)
        x_vec(c,XV_MOVUPS_ST,vl,i,0,xm(SP,80+i*width),0);
    x_vec(c,XV_XORPS,vl,0,0,xr(0),0);
    for (int i = 0; i < 32; ++i) x_vec(c,XV_ADDSS,vl ? 128 : 0,0,0,xm(SP,80+i*4),0);
    x_form(c,0x57e,32,0,32,xr(R12),vl ? 0 : -1,0,0);
}

void vector_loop(Code *g, const Plan *p) {
    if (p->ir.op == DOT) dot(g,p);
    else if (p->avx2) classify(g,p);
    else classify_sse2(g,p);
    if (p->avx2) x_put(&g->x,0x77f8c5,3); /* vzeroupper */
}
