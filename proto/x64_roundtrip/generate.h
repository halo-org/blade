/* Independent intent log, written directly from each encoder request.
   Labels stay live until relocation and decoder comparison are complete. */
typedef struct {
    unsigned start, end, bits, source_bits, cc, factors, vl, left;
    enum X86Op op;
    Arg dst, src;
    uint64_t extra;
    const XLabel *target;
} Intent;

typedef struct {
    uint8_t bytes[256];
    XFix fix[16];
    XLabel end, sub;
    XCode code;
    Intent plan[16];
    unsigned count;
} Stream;

static uint64_t state = UINT64_C(0x08c70afc2a65321d);
static uint64_t draw(void)
{
    state ^= state >> 12;
    state ^= state << 25;
    state ^= state >> 27;
    return state * UINT64_C(2685821657736338717);
}

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))
#define PICK(a) ((a)[draw() % COUNT(a)])
static int gp(void) { return draw() % 16; }
static int coin(void) { return draw() & 1; }
static unsigned bits(void) { return 8u << (draw() % 4); }
static Arg reg(int i) { return i >= X_AH ? (Arg){HIGH,i-X_AH} : (Arg){REG,i}; }
static Arg number(uint64_t v) { return (Arg){IMM,v}; }
static Arg address(uint64_t v) { return (Arg){MEM,v}; }
static const Arg none = {0}; /* Decoder's absent operand. */

static uint64_t value(void)
{
    static const uint64_t edge[] = {
        0, 1, -1, 15, 16, 31, 32, 63, 64, -129, -128, 127, 128, UINT8_MAX,
        INT16_MAX, INT16_MIN, INT32_MAX, INT32_MIN, UINT32_MAX, INT64_MIN,
        INT64_MAX, UINT64_C(0xaaaaaaaaaaaaaaaa), UINT64_C(0x5555555555555555)
    };
    return coin() ? draw() : PICK(edge);
}

static int64_t immediate(unsigned w)
{
    uint64_t v = value();
    return w == 8 ? (int8_t)v : w == 16 ? (int16_t)v : (int32_t)v;
}

static void randomize(void)
{
    static const uint32_t fp[] = {0, 0x80000000, 1, 0x80000001, 0x007fffff,
        0x00800000, 0x7f800000, 0xff800000, 0x7fc01234, 0x7f801111, 0x3f800000};
    initial.rflags = 0x202 | (draw() & STATUS);
    initial.mxcsr = 0x1f80;
    for (int i = 0; i < 16; ++i) {
        initial.gpr[i] = value();
        for (int j = 0; j < 8; ++j)
            initial.ymm[i].d[j] = draw() % 4 ? (uint32_t)draw() : PICK(fp);
    }
    initial.gpr[RSP] = (uintptr_t)arena + PAGE - 128;
    for (int i = 0; i < PAGE; i += 8) {
        uint64_t n = draw();
        memcpy(arena+i, &n, sizeof n);
    }
}

static Intent *note(Stream *s, enum X86Op op, unsigned w, Arg dst, Arg src)
{
    unsigned start = s->count ? s->plan[s->count-1].end : 0;
    if (s->code.error || s->count == COUNT(s->plan) || s->code.n <= start) {
        fprintf(stderr, "encoder failed: op=%u error=%d\n", op, s->code.error);
        exit(1);
    }
    Intent *i = &s->plan[s->count++];
    *i = (Intent){.op=op, .bits=w, .start=start, .end=s->code.n, .dst=dst, .src=src};
    return i;
}

static enum X86Op alu_op(enum XAlu op)
{
    static const enum X86Op model[] = {ADD,OR,ADC,SBB,AND,SUB,XOR,CMP,MOV,TEST,XCHG};
    return model[op];
}

static void alu(Stream *s, enum XAlu op, unsigned w, int r, XRM rm, Arg arg, int store)
{
    x_alu(&s->code, op, w, r, rm, store);
    int rev = store || op == X_TEST || op == X_XCHG;
    note(s, alu_op(op), w, rev ? arg : reg(r), rev ? reg(r) : arg);
}

static void constant(Stream *s, enum XAlu op, unsigned w, XRM rm, Arg arg, int64_t k)
{
    x_imm(&s->code, op, w, rm, k);
    note(s, alu_op(op), w, arg, number(k));
}

static void unary(Stream *s, enum XUnary op, unsigned w, XRM rm, Arg arg)
{
    static const enum X86Op model[] = {INC,DEC,NOT,NEG,MUL,IMUL,DIV,IDIV};
    x_unary(&s->code, op, w, rm);
    note(s, model[op], w, arg, none)->factors = op >= X_MUL;
}

static void rotate(Stream *s, unsigned w, XRM rm, Arg arg)
{
    static const int counts[] = {X_CL,0,1,2,7,8,9,15,16,17,31,32,33,63,64,65,127,255};
    static const int group[] = {X_ROL,X_ROR,X_RCL,X_RCR,X_SHL,X_SHR,X_SAR};
    static const enum X86Op model[] = {ROL,ROR,RCL,RCR,SHL,SHR,SAR};
    unsigned k = draw() % COUNT(group);
    int count = coin() ? PICK(counts) : (int)(draw() % 256);
    x_shift(&s->code, group[k], w, rm, count);
    note(s, model[k], w, arg, count == X_CL ? reg(RCX) : number(count));
}

/* The expected address is chosen before designing an addressing mode.
   Solve for one base/index so all native memory access stays in page 0. */
static XRM location(Stream *s, uintptr_t addr, unsigned mode)
{
    static const int disp[] = {0,1,-1,127,128,-128,-129,INT32_MIN,INT32_MAX};
    static const int base[] = {X_SP,X_BP,X_R12,X_R13,X_AX,X_DI,X_R8,X_R15};
    int b = PICK(base), i = gp(), scale = 1 << (draw() % 4);
    int32_t d = PICK(disp);
    if (mode == 0) return xip(&s->end, (int32_t)(addr-(uintptr_t)snapshot));
    if (mode == 1) return xm(X_NONE, (int32_t)addr);
    if (i == X_SP || i == b) i = b == X_R12 ? X_R11 : X_R12;
    if (mode == 2) {
        d = (int32_t)(((uint32_t)d & -(unsigned)scale) | (addr & (scale-1)));
        initial.gpr[i] = (addr - d) / scale;
        return xs(X_NONE, i, scale, d);
    }
    if (mode == 3) {
        initial.gpr[b] = addr - d;
        return xm(b,d);
    }
    if (mode == 4 && b != X_R12) i = X_R12;
    initial.gpr[b] = addr - initial.gpr[i]*scale - d;
    return xs(b,i,scale,d);
}

static void vector(Stream *s, unsigned vl, enum XVec op, enum X86Op model,
                   int r, int left, XRM rm, Arg arg)
{
    int store = op == XV_MOVDQU_ST;
    if (op & XV_TWO) left = 0;
    else if (!vl) left = r;
    x_vec(&s->code, op, vl, r, left, rm, 0);
    Intent *i = note(s, model, 0, store ? arg : reg(r), store ? reg(r) : arg);
    i->vl = vl ? vl : 128;
    i->left = vl ? left : 0;
}

static void simd_stream(Stream *s, unsigned vl, unsigned mode)
{
    static const struct {enum XVec enc; enum X86Op sse, avx;} ops[] = {
        {XV_PADDD,PADDD,VPADDD}, {XV_PADDQ,PADDQ,VPADDQ}, {XV_PXOR,PXOR,VPXOR},
        {XV_POR,POR,VPOR}, {XV_PAND,PAND,VPAND}, {XV_PCMPEQB,PCMPEQB,VPCMPEQB},
        {XV_ADDPS,ADDPS,VADDPS}, {XV_MULPS,MULPS,VMULPS}
    };
    unsigned k = draw() % COUNT(ops);
    uintptr_t addr = (uintptr_t)arena + draw()%4000;
    int mem = coin();
    if (!vl && mem) addr &= ~(uintptr_t)15;
    XRM m = location(s,addr,mode);
    int src = gp(), dest = gp(), right = gp();
    vector(s,vl,XV_MOVDQU,vl ? VMOVDQU : MOVDQU,src,0,m,address(addr));
    vector(s,vl,ops[k].enc,vl ? ops[k].avx : ops[k].sse,dest,src,
           mem ? m : xr(right), mem ? address(addr) : reg(right));
    vector(s,vl,XV_MOVDQU_ST,vl ? VMOVDQU : MOVDQU,dest,0,m,address(addr));
    vector(s,vl,XV_PMOVMSKB,vl ? VPMOVMSKB : PMOVMSKB,gp(),0,xr(dest),reg(dest));
}

static void generate(Stream *s, unsigned index)
{
    *s = (Stream){0};
    s->code = x_init(s->bytes, sizeof s->bytes, s->fix, COUNT(s->fix));
    XCode *c = &s->code;
    unsigned w = bits(), mode = draw()%7;
    unsigned wide = w == 8 ? 64 : w;
    int r = gp(), t = gp();
    uintptr_t at = (uintptr_t)arena + draw()%4000;
    uint64_t *g = initial.gpr;
    switch (index % 20) {
    case 0: case 1: case 2: {
        constant(s,X_MOV,w,xr(r),reg(r),w == 64 ? (int64_t)value() : immediate(w));
        for (unsigned j = 0; j < 4; ++j) {
            enum XAlu op = draw() % (X_XCHG+1);
            int store = coin();
            alu(s,op,w,r,xr(t),reg(t),store);
            r = t;
            t = gp();
        }
        rotate(s,w,xr(r),reg(r));
        break;
    }
    case 3: { /* No REX prefix for AH..BH. */
        r = X_AH + draw()%4;
        t = draw()%4;
        constant(s,X_MOV,8,xr(r),reg(r),immediate(8));
        alu(s,X_XCHG,8,r,xr(t),reg(t),1);
        x_extend(c,0,32,t,8,xr(r));
        note(s,MOVZX,32,reg(t),reg(r))->source_bits = 8;
        break;
    }
    case 4: case 5: case 6: {
        int swap = index % 20 == 5;
        if (swap) at &= ~(uintptr_t)7; /* Avoid split locked cache lines. */
        XRM m = location(s,at,mode);
        Arg a = address(at);
        enum XAlu op = draw()%(X_TEST+1);
        constant(s,op,w,m,a,immediate(w));
        unary(s,draw()%4,w,m,a);
        alu(s,draw()%(X_TEST+1),w,r,m,a,1);
        rotate(s,w,m,a);
        if (swap) alu(s,X_XCHG,w,t,m,a,1);
        else {
            x_lea(c,wide,t,m);
            note(s,LEA,wide,reg(t),a);
        }
        break;
    }
    case 7: {
        XRM m = location(s,at,mode);
        int from = wide == 64 && coin() ? 32 : wide > 16 && coin() ? 16 : 8;
        int sign = from == 32 || coin();
        x_set(c,r,m);
        note(s,SETCC,8,address(at),none)->cc = r;
        x_extend(c,sign,wide,t,from,m);
        note(s,sign ? MOVSX : MOVZX,wide,reg(t),address(at))->source_bits = from;
        x_cmov(c,r,wide,r,xr(t));
        note(s,CMOVCC,wide,reg(r),reg(t))->cc = r;
        break;
    }
    case 8: case 9: case 10:
        simd_stream(s,index%20 == 8 ? 0 : index%20 == 9 ? 128 : 256,mode);
        break;
    case 11: {
        int32_t k = immediate(wide);
        XRM m = location(s,at,mode);
        x_imuli(c,wide,r,m,k);
        Intent *i = note(s,IMUL,wide,reg(r),address(at));
        i->factors = 3;
        i->extra = k;
        x_imul(c,wide,t,xr(r));
        note(s,IMUL,wide,reg(t),reg(r))->factors = 2;
        unary(s,coin() ? X_MUL : X_IMUL,w,xr(t),reg(t));
        break;
    }
    case 12: {
        int sign = coin();
        g[RBX] = 2 + draw()%100;
        if (sign && coin()) g[RBX] = -g[RBX];
        uint64_t high = sign && ((g[RAX] >> (w-1)) & 1) ? UINT64_MAX : 0;
        if (w == 8) g[RAX] = (g[RAX] & 255) | (high & 0xff00);
        else g[RDX] = high;
        unary(s,sign ? X_IDIV : X_DIV,w,xr(RBX),reg(RBX));
        alu(s,X_MOV,w,t,xr(RAX),reg(RAX),0);
        break;
    }
    case 13: {
        int stack = coin() ? 16 : 64;
        int off = 16 + draw()%64;
        x_stack(c,0,stack,xr(r));
        note(s,PUSH,stack,reg(r),none);
        x_stack(c,1,stack,xm(RSP,off));
        note(s,POP,stack,address(g[RSP]+off),none);
        int32_t k = immediate(32);
        x_pushi(c,k);
        note(s,PUSH,64,number(k),none);
        x_stack(c,1,64,xr(t));
        note(s,POP,64,reg(t),none);
        break;
    }
    case 14: {
        /* Return skips the subroutine via either a direct or conditional
           branch. The compare always sets ZF, and every instruction runs. */
        int indirect = coin();
        if (indirect) {
            x_indirect(c,X_CALL,xr(R11));
            note(s,CALL,64,none,reg(R11));
        } else {
            x_branch(c,X_CALL,&s->sub,0);
            note(s,CALL,64,none,none)->target = &s->sub;
        }
        int cc = coin() ? X_E : X_JMP;
        x_branch(c,cc,&s->end,coin());
        Intent *i = note(s,cc == X_E ? JCC : JMP,cc == X_E ? 0 : 64,none,none);
        i->target = &s->end;
        i->cc = cc;
        x_bind(c,&s->sub);
        alu(s,X_CMP,w,r,xr(r),reg(r),0);
        x_simple(c,X_RET);
        note(s,RET,64,none,none);
        break;
    }
    case 15: {
        int set = coin();
        x_simple(c,set ? X_STC : X_CLC);
        note(s,set ? STC : CLC,0,none,none);
        unary(s,coin() ? X_INC : X_DEC,w,xr(r),reg(r));
        alu(s,X_ADC,w,t,xr(r),reg(r),0);
        rotate(s,w,xr(t),reg(t));
        break;
    }
    case 16:
        x_simple(c,wide == 64 ? X_CDQE : wide == 32 ? X_CWDE : X_CBW);
        note(s,MOVSX,wide,reg(RAX),reg(RAX))->source_bits = wide/2;
        x_simple(c,wide == 64 ? X_CQO : wide == 32 ? X_CDQ : X_CWD);
        note(s,SIGN_HIGH,wide,reg(RDX),reg(RAX));
        x_simple(c,X_VZEROUPPER);
        note(s,VZEROUPPER,0,none,none);
        break;
    case 17:
        g[RBP] = at;
        x_simple(c,X_NOP);
        note(s,NOP,0,none,none);
        x_simple(c,X_LEAVE);
        note(s,LEAVE,64,reg(RBP),address(at));
        break;
    case 18: {
        /* Not taken, so the branch and its fall-through both execute. */
        alu(s,X_CMP,w,t,xr(t),reg(t),0);
        x_branch(c,X_NE,&s->end,coin());
        Intent *i = note(s,JCC,0,none,none);
        i->target = &s->end;
        i->cc = X_NE;
        alu(s,X_XCHG,w,r,xr(t),reg(t),1);
        break;
    }
    case 19:
        if (index == 19) {
            /* Fixed, inert Linux write(-1,NULL,0) returns -EBADF. */
            g[RDI] = UINT64_MAX;
            g[RSI] = g[RDX] = 0;
            constant(s,X_MOV,64,xr(RAX),reg(RAX),1);
            x_simple(c,X_SYSCALL);
            note(s,SYSCALL,0,none,none);
        } else {
            XRM m = location(s,at,mode);
            int cc = draw()%16;
            x_cmov(c,cc,wide,r,m);
            note(s,CMOVCC,wide,reg(r),address(at))->cc = cc;
            x_set(c,cc,xr(t));
            note(s,SETCC,8,reg(t),none)->cc = cc;
        }
        break;
    }
    x_bind(c,&s->end);
    if (!x_link(c) || !s->count || c->n != s->plan[s->count-1].end) abort();
    initial.rip = (uintptr_t)snapshot - c->n;
    if (s->sub.bound) g[R11] = initial.rip + s->sub.pos;
}
