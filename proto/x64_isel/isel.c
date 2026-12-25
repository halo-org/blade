#include "isel.h"
#include "simd.h"

typedef struct {
    XCode *x;
    const Mir *m;
    Stats *s;
    int opt, cmp_a, cmp_b, zero;
    unsigned narrow, uses[MAX_ROWS];
    XLabel labels[MAX_BLOCKS];
} Selector;

static int reg(const Selector *p, int id) { return p->m->row[id].reg; }
static void alu(XCode *x, enum XAlu op, int d, int a) {
    x_alu(x, op, 64, d, xr(a), 0);
}
static void mov(Selector *p, int d, int a) {
    if (p->opt && d == a) { p->s->moves++; return; }
    alu(p->x, X_MOV, d, a);
}
static void imm(Selector *p, int d, uint64_t n) {
    if (p->opt && n == 0) x_alu(p->x, X_XOR, 32, d, xr(d), 0);
    else x_imm(p->x, X_MOV, p->opt && n <= UINT32_MAX ? 32 : 64, xr(d), (int64_t)n);
}
static void lea(Selector *p, int d, XRM addr) {
    x_lea(p->x, 64, d, addr);
    p->s->leas++;
}
static void multiply(Selector *p, int d, int a, int64_t n) {
    if (p->opt && (n == 3 || n == 5 || n == 9)) lea(p, d, xs(a, a, n-1, 0));
    else if (x_i32(n)) x_imuli(p->x, 64, d, xr(a), n);
    else { imm(p, X_R10, (uint64_t)n); mov(p, d, a); x_imul(p->x, 64, d, xr(X_R10)); }
}

/* Generate floor(2^(64+s)/d) and the remainder without a 128-bit
 * runtime divide. 2^s < d < 2^(s+1), so a single subtract per bit
 * suffices. r >= d-r tests 2*r >= d without overflow. */
static uint64_t reciprocal(uint64_t d, int s, int sign, int *add) {
    uint64_t q = 0, r = UINT64_C(1) << s;
    for (int i = 0; i < 64; i++) {
        q <<= 1;
        if (r >= d-r) { r -= d-r; q++; }
        else r += r;
    }
    /* Round up. Signed numerators have a spare bit of precision. For
     * unsigned numerators with too much error, compute one extra bit. */
    *add = !sign && d-r >= (UINT64_C(1) << s);
    if (*add) q = q + q + (r >= d-r);
    return q + 1;
}

/* n survives in a non-implicit register. Return the quotient register. */
static int quotient(Selector *p, int n, uint64_t d, int sign) {
    XCode *x = p->x;
    int s = 0;
    for (uint64_t t = d; t > 1; t >>= 1) s++;
    if (!(d & (d-1))) {
        mov(p, X_AX, n);
        if (s && sign) {  /* bias negatives to truncate toward zero */
            x_shift(x, X_SAR, 64, xr(X_AX), 63);
            x_shift(x, X_SHR, 64, xr(X_AX), 64-s);
            alu(x, X_ADD, X_AX, n);
        }
        if (s) x_shift(x, sign ? X_SAR : X_SHR, 64, xr(X_AX), s);
        return X_AX;
    }
    int extra;
    uint64_t m = reciprocal(d, s, sign, &extra);
    imm(p, X_AX, m);
    x_unary(x, sign ? X_IMUL : X_MUL, 64, xr(n));
    if (sign && m >> 63) alu(x, X_ADD, X_DX, n);
    if (extra) { /* (high + n) / 2 without a 65-bit intermediate */
        mov(p, X_AX, n);
        alu(x, X_SUB, X_AX, X_DX);
        x_shift(x, X_SHR, 64, xr(X_AX), 1);
        alu(x, X_ADD, X_DX, X_AX);
    }
    x_shift(x, sign ? X_SAR : X_SHR, 64, xr(X_DX), s);
    if (sign) {
        mov(p, X_AX, n);
        x_shift(x, X_SHR, 64, xr(X_AX), 63);
        alu(x, X_ADD, X_AX, X_DX);
    }
    p->s->magic++;
    return sign ? X_AX : X_DX;
}

static void divide(Selector *p, const Row *r, const Row *prev) {
    XCode *x = p->x;
    int n = reg(p, r->a), sign = r->op >= SDIV;
    int rem = r->op == UMOD || r->op == SMOD;
    uint64_t k = (uint64_t)r->k;
    if (!k) { x->error = X_BAD; return; }
    int neg = sign && r->k < 0;
    uint64_t d = neg ? -k : k;
    if (!p->opt && !(sign && r->k == -1)) {
        mov(p, X_AX, n);
        if (sign) x_simple(x, X_CQO);
        else x_alu(x, X_XOR, 32, X_DX, xr(X_DX), 0);
        imm(p, X_R10, k);
        x_unary(x, sign ? X_IDIV : X_DIV, 64, xr(X_R10));
        mov(p, r->reg, rem ? X_DX : X_AX);
        return;
    }
    if (rem && !sign && !(d & (d-1)) && d-1 <= INT32_MAX) {
        mov(p, r->reg, n);
        x_imm(x, X_AND, 64, xr(r->reg), d-1);
        return;
    }
    if (n == X_AX || n == X_DX) { mov(p, X_R11, n); n = X_R11; }
    int q = X_AX;
    if (rem && prev && prev->op == (sign ? SDIV : UDIV) &&
        prev->a == r->a && prev->k == r->k && prev->reg != X_AX) {
        q = prev->reg;
        p->s->fused++;
    } else {
        q = quotient(p, n, d, sign);
        if (neg) x_unary(x, X_NEG, 64, xr(q));
    }
    if (rem) {
        multiply(p, X_AX, q, r->k);
        int dst = r->reg == X_AX ? X_R10 : r->reg;
        mov(p, dst, n);
        alu(x, X_SUB, dst, X_AX);
        if (dst != r->reg) mov(p, r->reg, dst);
    } else mov(p, r->reg, q);
    p->narrow &= ~((1u << X_AX) | (1u << X_DX));
}

static void forget_flags(Selector *p) { p->cmp_a = p->cmp_b = p->zero = -1; }
static void compare(Selector *p, int a, int b) {
    if (p->opt && p->cmp_a == a && p->cmp_b == b) { p->s->compares++; return; }
    alu(p->x, X_CMP, a, b);
    p->cmp_a = a;
    p->cmp_b = b;
    p->zero = -1;
}

static void predicate(Selector *p, const Row *r) {
    XCode *x = p->x;
    int dst = r->reg, cc = r->cc;
    compare(p, reg(p, r->a), reg(p, r->b));
    if (r->op == SEL) {
        int yes = reg(p, r->c), no = reg(p, r->d);
        if (dst == yes) { int t = yes; yes = no; no = t; cc ^= 1; }
        mov(p, dst, no);
        if (p->opt) {
            x_cmov(x, cc, 64, dst, xr(yes));
            p->s->cmov++;
        } else {
            /* rel8 branch over one three-byte 64-bit register move. */
            XLabel done = {x->n + 5, 1};
            x_branch(x, cc ^ 1, &done, 1);
            mov(p, dst, yes);
        }
    } else if (p->opt && r->op == MASK) {
        alu(x, X_SBB, dst, dst);
        p->s->sbb++;
    } else if (p->opt && r->op == CARRY) {
        mov(p, dst, reg(p, r->c));
        x_imm(x, X_ADC, 64, xr(dst), 0);
        p->s->adc++;
    } else {
        int t = r->op == BOOL ? dst : X_R10;
        x_set(x, r->op == BOOL ? cc : X_B, xr(t));
        x_extend(x, 0, 32, t, 8, xr(t));
        p->s->setcc++;
        if (r->op == MASK) { mov(p, dst, t); x_unary(x, X_NEG, 64, xr(dst)); }
        if (r->op == CARRY) { mov(p, dst, reg(p, r->c)); alu(x, X_ADD, dst, t); }
    }
    if (r->op == MASK || r->op == CARRY) forget_flags(p);
}

/* Only fold adjacent single-use producers. This preserves evaluation
 * order and avoids extending a register lifetime through a clobber. */
static int folded(const Selector *p, int id, int last) {
    if (!p->opt || id >= last || p->uses[id] != 1) return 0;
    const Row *r = p->m->row + id, *next = r+1;
    if (r->op == ADDR) return next->op == LOAD && next->a == id;
    return r->op == LOAD && (next->op == ADD || next->op == CRC) &&
           next->b == id && next->reg == reg(p, next->a);
}
static XRM address(Selector *p, int load) {
    int addr = p->m->row[load].a;
    if (addr+1 == load && folded(p, addr, load)) {
        const Row *r = p->m->row + addr;
        return xs(reg(p, r->a), reg(p, r->b), r->scale, r->k);
    }
    return xm(reg(p, addr), 0);
}

static void instruction(Selector *p, int id, int first, int last) {
    const Row *r = p->m->row + id;
    XCode *x = p->x;
    int d = r->reg, a = reg(p, r->a), b = reg(p, r->b);
    if (folded(p, id, last)) { p->s->fused++; return; }
    int narrow = 0, sets_zero = 0;
    if (r->op == ARG || r->op == PHI) return;
    if (r->op >= SEL && r->op <= MASK) {
        predicate(p, r);
        narrow = r->op == BOOL;
    } else {
        if (r->op != COPY && r->op != Z32) forget_flags(p);
        switch (r->op) {
        case LIT:
            imm(p, d, r->k);
            narrow = (uint64_t)r->k <= UINT32_MAX;
            break;
        case COPY:
            mov(p, d, a);
            narrow = (p->narrow >> a) & 1;
            break;
        case Z32:
            if (p->opt && d == a && (p->narrow & (1u << a))) p->s->zero_ext++;
            else x_alu(x, X_MOV, 32, d, xr(a), 0);
            narrow = 1;
            break;
        case ADD: case XOR: case CRC: {
            int memory = id > first && r->b == id-1 && folded(p, id-1, last);
            XRM src = memory ? address(p, id-1) : xr(b);
            if (r->op == ADD && p->opt && d != a && d != b) {
                lea(p, d, xs(a, b, 1, 0));
                break;
            }
            if (!memory && d == b && d != a) {
                if (r->op == CRC) { mov(p, X_R11, b); src = xr(X_R11); }
                else { src = xr(a); a = b; }
            }
            mov(p, d, a);
            if (r->op == CRC) {
                x_form(x, 0xef1, 64, d, 64, src, -1, 0, 0);
                narrow = 1;
            } else {
                x_alu(x, r->op == ADD ? X_ADD : X_XOR, 64, d, src, 0);
                sets_zero = 1;
            }
            break;
        }
        case MULI: multiply(p, d, a, r->k); break;
        case ADDI:
            if (p->opt && d != a) lea(p, d, xm(a, r->k));
            else {
                mov(p, d, a);
                x_imm(x, X_ADD, 64, xr(d), r->k);
                sets_zero = 1;
            }
            break;
        case SHRI:
            mov(p, d, a);
            x_shift(x, X_SHR, 64, xr(d), r->k);
            sets_zero = r->k != 0;
            narrow = r->k >= 32;
            break;
        case ADDR:
            if (p->opt) lea(p, d, xs(a, b, r->scale, r->k));
            else {
                int temp = d == a ? X_R11 : d;
                mov(p, temp, b);
                x_imuli(x, 64, temp, xr(temp), r->scale);
                alu(x, X_ADD, temp, a);
                if (r->k) x_imm(x, X_ADD, 64, xr(temp), r->k);
                if (temp != d) mov(p, d, temp);
            }
            break;
        case LOAD: x_alu(x, X_MOV, 64, d, address(p, id), 0); break;
        case UDIV: case UMOD: case SDIV: case SMOD:
            divide(p, r, id == first ? 0 : r-1);
            break;
        case POP: case CLZ: case CTZ: {
            unsigned op = r->op == POP ? 0x9b8 : r->op == CLZ ? 0x9bd : 0x9bc;
            x_form(x, op, 64, d, 64, xr(a), -1, 0, 0);
            narrow = 1;
            break;
        }
        default: x->error = X_BAD; return;
        }
    }
    if (p->cmp_a == d || p->cmp_b == d || p->zero == d) forget_flags(p);
    if (sets_zero) p->zero = d;
    p->narrow = (p->narrow & ~(1u << d)) | ((unsigned)narrow << d);
}

static void align_loop(Selector *p) {
    static const uint8_t nop[9][8] = {
        {0}, {0x90}, {0x66,0x90}, {15,31,0}, {15,31,64,0},
        {15,31,68,0,0}, {0x66,15,31,68,0,0}, {15,31,128,0,0,0,0},
        {15,31,132,0,0,0,0,0}
    };
    unsigned pad = -p->x->n & 15;
    while (pad) {
        unsigned n = pad > 8 ? 8 : pad;
        x_bytes(p->x, nop[n], n);
        pad -= n;
    }
    p->s->aligned++;
}

/* Widen a counted, immutable u64 add reduction on the fallthrough edge.
 * There are three loop-carried words: count, index, accumulator. Check
 * the back edges and that no other body result escapes. The original
 * body remains both the scalar tail and the target of its own latch. */
static void reduction(Selector *p, int block, int small) {
    int first = p->m->block[block].start, end = p->m->block[block].end;
    const Row *r = p->m->row, *exit = r+end;
    if ((end-first != 8 && end-first != 9) || exit->op != NZ ||
        exit->yes != block || exit->no == block || exit->a != end-1) return;
    const Row *inc = exit-2, *dec = exit-1;
    if (inc->op != ADDI || inc->k != 1 || dec->op != ADDI || dec->k != -1) return;
    int addr = first+3, load = addr+1, add = load+1, result = end-3;
    if (r[addr].op != ADDR || r[addr].a >= first || r[addr].b != inc->a ||
        r[addr].scale != 8 || r[addr].k > INT32_MAX-32 ||
        r[load].op != LOAD || r[load].a != addr || r[add].op != ADD ||
        r[add].b != load) return;
    if (result != add && (r[result].op != COPY || r[result].a != add ||
                          p->uses[add] != 1)) return;
    /* Discover induction variables by use, independent of PHI order. */
    int phi[] = {dec->a, inc->a, r[add].a};
    for (int i = 0; i < 3; i++) {
        int v = phi[i];
        if (v < first || v >= addr || r[v].op != PHI || r[v].b != end-1-i ||
            p->uses[v] != (i == 1 ? 2u : 1u)) return;
    }
    if (p->uses[addr] != 1 || p->uses[load] != 1) return;
    int count = dec->reg, index = inc->reg, acc = r[result].reg, base = reg(p,r[addr].a);
    if (count == index || count == acc || index == acc ||
        base == count || base == index || base == acc) return;

    XCode *x = p->x;
    x_imm(x, X_CMP, 64, xr(count), 8);
    x_branch(x, X_B, p->labels+block, small);
    x_vec(x, XV_PXOR, 128, 0, 0, xr(0), 0);
    x_vec(x, XV_PXOR, 128, 1, 1, xr(1), 0);
    align_loop(p);
    XLabel vector = {0};
    x_bind(x, &vector);
    x_vec(x, XV_PADDQ, 256, 0, 0, xs(base,index,8,r[addr].k), 0);
    x_vec(x, XV_PADDQ, 256, 1, 1, xs(base,index,8,r[addr].k+32), 0);
    x_imm(x, X_ADD, 64, xr(index), 8);
    x_imm(x, X_SUB, 64, xr(count), 8);
    x_imm(x, X_CMP, 64, xr(count), 8);
    x_branch(x, X_AE, &vector, 1);
    x_vec(x, XV_PADDQ, 256, 0, 0, xr(1), 0);
    x_vec(x, XV_VEXTRACTI128, 256, 0, 0, xr(1), 1);
    x_vec(x, XV_PADDQ, 128, 0, 0, xr(1), 0);
    x_vec(x, XV_PSHUFD, 128, 1, 0, xr(0), 0x4e);
    x_vec(x, XV_PADDQ, 128, 0, 0, xr(1), 0);
    x_movd(x, 1, 64, 0, xr(X_R11), 1);
    x_simple(x, X_VZEROUPPER);
    alu(x, X_ADD, acc, X_R11);
    alu(x, X_TEST, count, count);
    x_branch(x, X_E, p->labels+exit->no, small);
    p->s->reductions++;
}

/* Trace layout greedily follows the likely edge if it is unplaced.
 * Once a loop is closed, prefer falling out over jumping around a latch. */
static void layout(const Mir *m, int *order, int opt) {
    unsigned used = 0;
    int b = 0;
    for (int i = 0; i < m->nb; i++) {
        order[i] = b;
        used |= 1u << b;
        if (i+1 == m->nb) break;
        const Row *r = &m->row[m->block[b].end];
        int hot = r->likely || r->op == JUMP ? r->yes : r->no;
        int cold = hot == r->yes ? r->no : r->yes;
        if (opt && r->op != RETURN && !(used & (1u << hot))) b = hot;
        else if (opt && (r->op == BR || r->op == NZ) && !(used & (1u << cold))) b = cold;
        else { b = 0; while (used & (1u << b)) b++; }
    }
}

static void terminate(Selector *p, const Row *r, int next, int small) {
    int a = reg(p, r->a), t = r->yes, f = r->no, cc = r->cc;
    XCode *x = p->x;
    if (r->op == RETURN) { mov(p, X_AX, a); x_simple(x, X_RET); return; }
    if (r->op == JUMP) f = t;
    else {
        if (r->op == NZ) {
            if (p->opt && p->zero == a) p->s->tests++;
            else alu(x, X_TEST, a, a);
            cc = X_NE;
        } else compare(p, a, reg(p, r->b));
        if (p->opt && t == next) { t = f; f = next; cc ^= 1; }
        x_branch(x, cc, p->labels+t, small);
    }
    if (p->opt && f == next) p->s->fallthrough++;
    else x_branch(x, X_JMP, p->labels+f, small);
}

static int check(Selector *p) {
    const Mir *m = p->m;
    if (!m || m->nb < 1 || m->nb > MAX_BLOCKS || m->n < 1 || m->n >= MAX_ROWS) return 0;
    static const unsigned arity[] = {
        [ARG]=0, [PHI]=2, [LIT]=0, [COPY]=1, [Z32]=1, [ADD]=2, [XOR]=2,
        [MULI]=1, [ADDI]=1, [SHRI]=1, [ADDR]=2, [LOAD]=1,
        [UDIV]=1, [UMOD]=1, [SDIV]=1, [SMOD]=1, [SEL]=4, [BOOL]=2,
        [CARRY]=3, [MASK]=2, [POP]=1, [CLZ]=1, [CTZ]=1, [CRC]=2,
        [BR]=2, [NZ]=1, [JUMP]=0, [RETURN]=1
    };
    int id = 1;
    for (int b = 0; b < m->nb; b++) {
        int end = m->block[b].end;
        if (id != m->block[b].start || end < id || end > m->n) return 0;
        for (; id <= end; id++) {
            const Row *r = m->row + id;
            if ((unsigned)r->op > RETURN || (id == end) != (r->op >= BR)) return 0;
            unsigned allowed = (1u<<X_AX)|(1u<<X_CX)|(1u<<X_DX)|(1u<<X_DI)|
                               (1u<<X_SI)|(1u<<X_R8)|(1u<<X_R9);
            if (r->reg >= 16 || !(allowed & (1u << r->reg)) || r->cc >= X_JMP ||
                r->yes >= m->nb || r->no >= m->nb) return 0;
            int operand[] = {r->a, r->b, r->c, r->d};
            for (unsigned i = 0; i < 4; i++) {
                int v = operand[i];
                if (i >= arity[r->op]) { if (v) return 0; continue; }
                if (!v || v > m->n || m->row[v].op >= BR) return 0;
                if (r->op == PHI ? reg(p, v) != r->reg : v >= id) return 0;
                p->uses[v]++;
            }
            if ((r->op == ADDR || r->op == ADDI) && !x_i32(r->k)) return 0;
            if (r->op == ADDR && r->scale != 1 && r->scale != 2 &&
                r->scale != 4 && r->scale != 8) return 0;
            if (r->op == SHRI && (uint64_t)r->k >= 64) return 0;
        }
    }
    return id == m->n + 1;
}

int select_x64(XCode *x, const Mir *m, int opt, Stats *s) {
    Stats unused;
    Selector p;
    p.x = x;
    p.m = m;
    p.s = s ? s : &unused;
    p.opt = opt;
    for (int i = 0; i < MAX_ROWS; i++) p.uses[i] = 0;
    if (!x || x->error) return 0;
    if (!check(&p)) { x->error = X_BAD; return 0; }
    int order[MAX_BLOCKS];
    layout(m, order, opt);
    XCode start = *x;
    /* Try a compact branch encoding first. Replay with rel32 if any
     * displacement does not fit, including padding inserted for loops. */
    for (int small = !!opt; ; small--) {
        *x = start;
        *p.s = (Stats){0};
        for (int i = 0; i < m->nb; i++) p.labels[i] = (XLabel){0};
        for (int i = 0; i < m->nb && !x->error; i++) {
            int b = order[i], first = m->block[b].start, end = m->block[b].end;
            if (opt && m->block[b].loop) {
                reduction(&p, b, small);
                align_loop(&p);
            }
            x_bind(x, p.labels+b);
            forget_flags(&p);
            p.narrow = 0;
            for (int j = first; j < end; j++) instruction(&p, j, first, end);
            terminate(&p, m->row+end, i+1 < m->nb ? order[i+1] : -1, small);
        }
        if (x_link(x)) return 1;
        if (!small || x->error != X_RANGE) return 0;
    }
}
