#include "internal.h"
#include "simd.h"

// A loop plan is selected by SSA def-use relationships, never a function
// name. Loads must be from readable slices of length n. No traps, writes,
// calls or other effects may be speculated across a scan exit.
typedef enum { NONE, FIND_EQ8, FIND_GT32, SUM_PRODUCTS32 } Reduction;
// Map semantic operand roles to arbitrary argument positions. The same
// input may fill multiple roles (e.g. a self dot product).
static bool arg(const Fn *f, int id, int *role) {
    if (f->ins[id].op != ARG) return false;
    *role = f->ins[id].k;
    return true;
}
static bool lit(const Fn *f, int id, Word value) {
    return f->ins[id].op == LIT && f->ins[id].k == value;
}
static bool pair(Ins i, Op op, int a, int b) {
    return i.op == op && ((i.v[0] == a && i.v[1] == b) ||
           (commutes(op) && i.v[0] == b && i.v[1] == a));
}
static bool load(const Fn *f, Ins i, Op op, int index, int *base) {
    return i.op == op && arg(f,i.v[0],base) && i.v[1] == index;
}
static Reduction match(const Fn *f, int roles[3]) {
    bool dot = f->nb == 4;
    if (!dot && f->nb != 5) return NONE;
    int latch = f->nb-2, exit = latch+1;
    if (term(f,0).op != JMP || succ(term(f,0),0) != 1 || f->b[1].n != 2+dot ||
        f->b[exit].n != 1 || term(f,exit).op != RET || f->b[latch].n != (dot ? 6 : 2)) return NONE;
    for (int j=0; j+1<f->b[0].n; ++j) {
        Op op = f->ins[ID(f,0,j)].op;
        if (op != ARG && op != LIT) return NONE;
    }
    int i = ID(f,1,0), step = ID(f,latch,f->b[latch].n-2);
    Ins init=f->ins[i], update=f->ins[step], guard=term(f,1), back=term(f,latch);
    if (init.op != PHI || !lit(f,init.v[0],0) || init.v[1] != step ||
        update.op != ADD || update.v[0] != i || !lit(f,update.v[1],1) ||
        guard.op != BLT || guard.v[0] != i || !arg(f,guard.v[1],roles+(dot ? 2 : 1)) ||
        succ(guard,0)!=2 || succ(guard,1)!=exit || back.op!=JMP || succ(back,0)!=1) return NONE;
    int result = term(f,exit).v[0];
    if (dot) {
        int sum=ID(f,1,1), a=ID(f,2,0), b=ID(f,2,1), m=ID(f,2,2), next=ID(f,2,3);
        Ins acc=f->ins[sum];
        if (result == sum && acc.op == PHI && lit(f,acc.v[0],0) && acc.v[1] == next &&
            load(f,f->ins[a],LOAD32,i,roles) && load(f,f->ins[b],LOAD32,i,roles+1) &&
            pair(f->ins[m],MUL,a,b) && pair(f->ins[next],ADD,sum,m)) return SUM_PRODUCTS32;
        return NONE;
    }
    if (f->b[2].n != 2 || result != i) return NONE;
    int read = ID(f,2,0);
    Ins cmp=term(f,2);
    if (succ(cmp,0)!=exit || succ(cmp,1)!=latch) return NONE;
    if (load(f,f->ins[read],LOAD8,i,roles) && cmp.op==BEQ && cmp.v[0]==read && arg(f,cmp.v[1],roles+2))
        return FIND_EQ8;
    if (load(f,f->ins[read],LOAD32,i,roles) && cmp.op==BLT && cmp.v[1]==read && arg(f,cmp.v[0],roles+2))
        return FIND_GT32;
    return NONE;
}

// Legacy SSE2 is destructive. VEX uses the same explicit left source for
// these reductions. Pass only complete vectors to either instruction set.
static void dot(XCode *c, int vl, int lanes) {
    XLabel loop={0}, tail={0}, done={0};
    x_alu(c,X_XOR,32,X_AX,xr(X_AX),0);
    x_alu(c,X_XOR,32,X_CX,xr(X_CX),0);
    x_alu(c,X_MOV,64,X_R8,xr(X_DX),0);
    x_imm(c,X_AND,64,xr(X_R8),-lanes);
    x_branch(c,X_E,&tail,0);
    for (int r=0;r<2;++r) x_vec(c,XV_PXOR,vl,r,r,xr(r),0);
    x_bind(c,&loop);
    // pmuludq multiplies even lanes only. Swap adjacent dwords to form
    // the odd products, then sum independent wrapping 64-bit lanes.
    x_vec(c,XV_MOVDQU,vl,2,0,xs(X_DI,X_CX,4,0),0);
    x_vec(c,XV_MOVDQU,vl,3,0,xs(X_SI,X_CX,4,0),0);
    x_vec(c,XV_PSHUFD,vl,4,0,xr(2),0xb1);
    x_vec(c,XV_PSHUFD,vl,5,0,xr(3),0xb1);
    x_vec(c,XV_PMULUDQ,vl,2,2,xr(3),0);
    x_vec(c,XV_PMULUDQ,vl,4,4,xr(5),0);
    x_vec(c,XV_PADDQ,vl,0,0,xr(2),0);
    x_vec(c,XV_PADDQ,vl,1,1,xr(4),0);
    x_imm(c,X_ADD,64,xr(X_CX),lanes);
    x_alu(c,X_CMP,64,X_CX,xr(X_R8),0);
    x_branch(c,X_B,&loop,1);
    x_vec(c,XV_PADDQ,vl,0,0,xr(1),0);
    if (vl) {
        x_vec(c,XV_VEXTRACTI128,256,0,0,xr(2),1);
        x_vec(c,XV_PADDQ,128,0,0,xr(2),0);
    }
    int half = vl ? 128 : 0;
    x_vec(c,XV_PSHUFD,half,1,0,xr(0),0x4e);
    x_vec(c,XV_PADDQ,half,0,0,xr(1),0);
    x_movd(c,!!vl,64,0,xr(X_AX),1);
    x_bind(c,&tail);
    x_alu(c,X_CMP,64,X_CX,xr(X_DX),0);
    x_branch(c,X_AE,&done,1);
    x_alu(c,X_MOV,32,X_R8,xs(X_DI,X_CX,4,0),0);
    x_alu(c,X_MOV,32,X_R9,xs(X_SI,X_CX,4,0),0);
    x_imul(c,64,X_R8,xr(X_R9));
    x_alu(c,X_ADD,64,X_AX,xr(X_R8),0);
    x_unary(c,X_INC,64,xr(X_CX));
    x_branch(c,X_JMP,&tail,1);
    x_bind(c,&done);
    if (vl) x_simple(c,X_VZEROUPPER);
    x_simple(c,X_RET);
    x_link(c);
}

static void find(XCode *c, int vl, bool byte, int lanes) {
    XLabel loop={0}, found={0}, tail={0}, done={0}, absent={0};
    x_alu(c,X_MOV,64,X_R9,xr(X_DX),0);
    x_shift(c,X_SHR,64,xr(X_R9),byte ? 8 : 32);
    x_branch(c,X_NE,&absent,0);
    x_alu(c,X_XOR,32,X_AX,xr(X_AX),0);
    x_alu(c,X_MOV,64,X_R8,xr(X_SI),0);
    x_imm(c,X_AND,64,xr(X_R8),-lanes);
    x_branch(c,X_E,&tail,0);
    x_movd(c,!!vl,32,1,xr(X_DX),0);
    if (vl) x_vec(c,byte ? XV_VPBROADCASTB : XV_VPBROADCASTD,vl,1,0,xr(1),0);
    else {
        if (byte) {
            x_vec(c,XV_PUNPCKLBW,0,1,1,xr(1),0);
            x_vec(c,XV_PUNPCKLWD,0,1,1,xr(1),0);
        }
        x_vec(c,XV_PSHUFD,0,1,0,xr(1),0);
    }
    if (!byte) {
        // XOR the sign bit on both operands to implement unsigned >.
        x_vec(c,XV_PCMPEQD,vl,2,2,xr(2),0);
        x_vshift(c,XV_PSLLD,vl,2,2,31);
        x_vec(c,XV_PXOR,vl,1,1,xr(2),0);
    }
    x_bind(c,&loop);
    x_vec(c,XV_MOVDQU,vl,0,0,xs(X_DI,X_AX,byte ? 1 : 4,0),0);
    if (!byte) x_vec(c,XV_PXOR,vl,0,0,xr(2),0);
    x_vec(c,byte ? XV_PCMPEQB : XV_PCMPGTD,vl,0,0,xr(1),0);
    x_vec(c,byte ? XV_PMOVMSKB : XV_MOVMSKPS,vl,X_CX,0,xr(0),0);
    x_alu(c,X_TEST,32,X_CX,xr(X_CX),0);
    x_branch(c,X_NE,&found,1);
    x_imm(c,X_ADD,64,xr(X_AX),lanes);
    x_alu(c,X_CMP,64,X_AX,xr(X_R8),0);
    x_branch(c,X_B,&loop,1);
    x_bind(c,&tail);
    x_alu(c,X_CMP,64,X_AX,xr(X_SI),0);
    x_branch(c,X_AE,&done,1);
    x_alu(c,X_CMP,byte ? 8 : 32,X_DX,xs(X_DI,X_AX,byte ? 1 : 4,0),0);
    x_branch(c,byte ? X_E : X_B,&done,1);
    x_unary(c,X_INC,64,xr(X_AX));
    x_branch(c,X_JMP,&tail,1);
    x_bind(c,&found);
    x_form(c,0x1bc,32,X_CX,32,xr(X_CX),-1,0,0); // bsf ecx,ecx (nonzero mask)
    x_alu(c,X_ADD,64,X_AX,xr(X_CX),0);
    x_bind(c,&done);
    if (vl) x_simple(c,X_VZEROUPPER);
    x_simple(c,X_RET);
    x_bind(c,&absent);
    x_alu(c,X_MOV,64,X_AX,xr(X_SI),0);
    x_simple(c,X_RET);
    x_link(c);
}

int vectorize(const Fn *f, Stage stage, uint8_t *dst, int capacity) {
    int roles[3];
    Reduction plan = match(f,roles);
    if (!plan) return 0;
    int vl = stage == AVX2 ? 256 : 0;
    int lanes = (vl ? 256 : 128) / (plan == FIND_EQ8 ? 8 : 32);
    XFix fix[16];
    XCode c = x_init(dst,capacity,fix,16);
    int abi[] = {X_DI,X_SI,X_DX};
    for (int i=0;i<3;++i) if (roles[i]!=i)
        x_alu(&c,X_MOV,64,X_R9+i,xr(abi[roles[i]]),0);
    for (int i=0;i<3;++i) if (roles[i]!=i)
        x_alu(&c,X_MOV,64,abi[i],xr(X_R9+i),0);
    if (plan == SUM_PRODUCTS32) dot(&c,vl,lanes);
    else find(&c,vl,plan == FIND_EQ8,lanes);
    return c.error ? -1 : (int)c.n;
}
