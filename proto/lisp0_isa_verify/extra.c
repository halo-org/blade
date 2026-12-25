#include "extra.h"

uint64_t access_faults;
static void *checked_ptr(X86 *x, uint64_t addr, size_t n, unsigned access)
{
    void *p = x86_ptr(x,addr,n,access);
    if (!p) ++access_faults;
    return p;
}

/* Build a private copy of the repository interpreter. Its decoder, checked
   fetch, ModRM addressing, subtraction and flag masks stay authoritative. */
#define x86_ptr checked_ptr
#include "x86.c"

static enum X86Result strings(X86 *x, Trace *t, enum Form op)
{
    U *r = x->cpu.gpr;
    unsigned width = op == STOSQ_REP || op == MOVSQ_ONE || op == MOVSQ_REP ? 8 : 1;
    U delta = x->cpu.rflags & DF ? -(U)width : width;
    int repeat = op != MOVSQ_ONE && op != STOSB_ONE;
    int reads_si = op != SCASB_NE && op != STOSB_ONE && op != STOSQ_REP;
    int compare = op == SCASB_NE || op == CMPSB_E;
    while (!repeat || r[RCX]) {
        uint8_t *src = reads_si ? x86_ptr(x,r[RSI],width,READ) : NULL;
        uint8_t *dst = x86_ptr(x,r[RDI],width,compare ? READ : WRITE);
        if (!dst || (reads_si && !src)) return PAGE_FAULT;
        U value = r[RAX];
        /* A temporary per iteration also handles overlapping moves. */
        if (reads_si) memcpy(&value,src,width);
        if (compare) arithmetic(x,CMP,value & 255,*dst,8);
        else memcpy(dst,&value,width);
        ++t->strings;
        if (reads_si) r[RSI] += delta;
        r[RDI] += delta;
        if (!repeat) break;
        --r[RCX];
        if (compare && !!(x->cpu.rflags & ZF) != (op == CMPSB_E)) break;
    }
    return STEP;
}

static enum X86Result extension(Decode d, Trace *t)
{
    X86 *x = d.x;
    d.length = 0;
    unsigned b = byte(&d);
    enum Form op;
    if (b == 0xf2 && byte(&d) == 0xae) op = SCASB_NE;
    else if (b == 0xf3) {
        b = byte(&d);
        if (b == 0xa6) op = CMPSB_E;
        else if (b == 0xa4) op = MOVSB_REP;
        else if (b == 0x48) {
            b = byte(&d);
            if (b == 0xa5) op = MOVSQ_REP;
            else if (b == 0xab) op = STOSQ_REP;
            else return d.fault ? d.fault : INVALID;
        } else return d.fault ? d.fault : INVALID;
    } else if (b == 0xaa) op = STOSB_ONE;
    else if (b == 0xf8 || b == 0xf9) {
        op = b == 0xf8 ? CLC_ONE : STC_ONE;
        update_flags(x,CF,b & 1,0);
    } else if (b == 0x48) {
        b = byte(&d);
        if (b == 0x99) {
            op = CQO_ONE;
            x->cpu.gpr[RDX] = -(x->cpu.gpr[RAX] >> 63);
        } else if (b == 0xa5) op = MOVSQ_ONE;
        else if (b == 0x0f && byte(&d) == 0xba) {
            unsigned m = byte(&d), group = m >> 3 & 7;
            if (group != 5 && group != 6) return d.fault ? d.fault : INVALID;
            op = group == 5 ? BTS_Q : BTR_Q;
            d.rex = 0x48;
            Arg dst = rm(&d,m,64);
            U bit = UINT64_C(1) << (byte(&d) & 63);
            if (d.fault) return d.fault;
            if (dst.kind == REL) dst = (Arg){MEM,x->cpu.rip+d.length+dst.value};
            if (dst.kind == MEM && !x86_ptr(x,dst.value,8,READ|WRITE)) return PAGE_FAULT;
            U value = load(x,dst,64);
            store(x,dst,64,op == BTS_Q ? value | bit : value & ~bit);
            /* Conservatively expose only the bit returned in CF. */
            update_flags(x,CF,!!(value & bit),STATUS & ~CF);
        } else return d.fault ? d.fault : INVALID;
    } else return d.fault ? d.fault : INVALID;
    if (d.fault) return d.fault;
    if (op <= STOSQ_REP) {
        enum X86Result status = strings(x,t,op);
        if (status != STEP) return status;
    }
    ++t->forms[op];
    x->cpu.rip += d.length;
    return STEP;
}

enum X86Result audited_step(X86 *x, Trace *trace)
{
    if (x->os.exited) return HALT;
    U off = x->cpu.rip - x->base;
    if (off >= x->size || !(x->permissions[off/PAGE] & EXEC)) return PAGE_FAULT;
    Decode d = {.x=x, .fetch=x->memory+off, .available=PAGE-off%PAGE};
    int valid = decode(&d);
    if (d.fault) return d.fault;
    if (!valid) return extension(d,trace);
    unsigned needs = 0;
    if (d.op == ADC || d.op == SBB) needs = CF;
    if (d.op == JCC || d.op == SETCC || d.op == CMOVCC) {
        static const unsigned flags[] = {OF,CF,ZF,CF|ZF,SF,PF,SF|OF,SF|OF|ZF};
        needs = flags[d.cc >> 1];
    }
    if (needs) {
        ++trace->flag_reads;
        if (needs & ~x->defined) {
            ++trace->undefined_reads;
            return GENERAL_PROTECTION;
        }
    }
    /* Use the unmodified step for every existing instruction. */
    return x86_step(x,NULL);
}
