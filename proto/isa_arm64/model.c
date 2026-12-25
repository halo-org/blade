#include "a64.h"

int load_elf(Cpu *c, const uint8_t *p, size_t n) {
    if (n < HEADER+4 || n > MEMORY-STACK || get_le(p, 8) != UINT64_C(0x10102464c457f)
        || get_le(p+16, 8) != UINT64_C(0x100b70002) || get_le(p+24, 8) != BASE+HEADER
        || get_le(p+32, 8) != 64 || get_le(p+52, 2) != 64 || get_le(p+54, 2) != 56
        || get_le(p+56, 2) != 1 || get_le(p+64, 8) != UINT64_C(0x500000001)
        || get_le(p+72, 8) || get_le(p+80, 8) != BASE || get_le(p+96, 8) != n
        || get_le(p+104, 8) != n || get_le(p+112, 8) != 65536) return 0;
    for (size_t i = 0; i < sizeof *c; ++i) ((uint8_t *)c)[i] = 0;
    for (size_t i = 0; i < n; ++i) c->mem[i] = p[i];
    c->pc = get_le(p+24, 8);
    c->sp = BASE + MEMORY;
    c->image_end = c->map_end = (n+PAGE-1) / PAGE * PAGE;
    return 1;
}

static int mapped(const Cpu *c, uint64_t address, uint64_t size, int write) {
    uint64_t pos = address - BASE;
    if (pos > MEMORY || size > MEMORY-pos || (write && pos < c->image_end)) return 0;
    return pos+size <= c->map_end || pos >= MEMORY-STACK || c->map_end == MEMORY-STACK;
}

/* Linux subset: read from fd 0, write to fd 1/2, private anonymous
 * RW mmap with no hint, exit_group. Negative errno in X0 on failure. */
static uint64_t service(Cpu *c) {
    uint64_t fd = c->x[0], addr = c->x[1], n = c->x[2];
    switch (c->x[8]) {
    case 63:
        if (fd) return -9;
        if (c->in_len > IO || c->in_pos > c->in_len) return -22;
        if (n > c->in_len - c->in_pos) n = c->in_len - c->in_pos;
        if (n && !mapped(c, addr, n, 1)) return -14;
        for (size_t j = 0; j < n; ++j) c->mem[addr-BASE+j] = c->in[c->in_pos++];
        return n;
    case 64: {
        if (fd != 1 && fd != 2) return -9;
        size_t *used = fd == 1 ? &c->out_len : &c->err_len;
        uint8_t *out = fd == 1 ? c->out : c->err;
        if (n && !mapped(c, addr, n, 0)) return -14;
        if (*used > IO) return -22;
        if (n > IO-*used) n = IO-*used;
        if (!n && c->x[2]) return -28;
        for (size_t j = 0; j < n; ++j) out[(*used)++] = c->mem[addr-BASE+j];
        return n;
    }
    case 94:
        c->halted = 1;
        c->status = (uint8_t)fd;
        return fd;
    case 222: {
        uint64_t len = c->x[1];
        if (c->x[0] || !len || c->x[2] != 3 || c->x[3] != 0x22
            || c->x[4] != UINT64_MAX || c->x[5]) return -22;
        if (c->map_end > MEMORY-STACK || len > MEMORY-STACK-c->map_end) return -12;
        size_t pos = c->map_end;
        c->map_end += (len+PAGE-1) / PAGE * PAGE;
        return BASE+pos;
    }
    default: return -38;
    }
}

static int holds(unsigned cond, unsigned flags) {
    int n = (flags >> 3) & 1, z = (flags >> 2) & 1, c = (flags >> 1) & 1, v = flags & 1;
    int tests[] = {z, c, n, v, c && !z, n == v, n == v && !z, 1};
    return tests[cond >> 1] ^ ((cond & 1) && cond != NV);
}

/* AddWithCarry(x, y, 0) or AddWithCarry(x, NOT(y), 1). */
static uint8_t nzcv(uint64_t x, uint64_t y, uint64_t r, int sub) {
    int carry = sub ? x >= y : r < x;
    uint64_t overflow = (x ^ r) & (x ^ (sub ? y : ~y));
    return ((r >> 63) << 3) | ((!r) << 2) | (carry << 1) | (overflow >> 63);
}

static uint64_t reg(const Cpu *c, unsigned r) { return r == 31 ? 0 : c->x[r]; }

enum Result step(Cpu *c, uint32_t word) {
    if (c->halted) return EXITED;
    Insn i;
    if (!decode(word, &i)) return BAD_WORD;
    uint64_t pc = c->pc + 4, a = reg(c, i.n), b = reg(c, i.m), r = 0;
    int dest = i.d < 31, sp_dest = 0;
    switch (i.op) {
    case MOVZ: r = (uint64_t)i.k << i.shift; break;
    case MOVK:
        r = (reg(c, i.d) & ~(UINT64_C(65535) << i.shift)) | ((uint64_t)i.k << i.shift);
        break;
    case ADDI: case SUBI: case ADDSI: case SUBSI: case CMPI:
        if (i.n == 31) a = c->sp;
        sp_dest = i.d == 31 && (i.op == ADDI || i.op == SUBI);
        b = i.k;
        /* fall through */
    case ADD: case SUB: case ADDS: case SUBS: case CMP: {
        int sub = i.op != ADD && i.op != ADDI && i.op != ADDS && i.op != ADDSI;
        r = sub ? a-b : a+b;
        if (i.op == CMPI || i.op == CMP) dest = 0;
        if (i.op != ADD && i.op != ADDI && i.op != SUB && i.op != SUBI) c->nzcv = nzcv(a, b, r, sub);
        break;
    }
    case MUL: r = a*b; break;
    case UDIV: r = b ? a/b : 0; break;
    case SDIV:
        if (b) {
            r = ((a >> 63) ? -a : a) / ((b >> 63) ? -b : b);
            if ((a ^ b) >> 63) r = -r;
        }
        break;
    case AND: r = a & b; break;
    case ORR: r = a | b; break;
    case EOR: r = a ^ b; break;
    case LSL: r = a << (b & 63); break;
    case LSR: r = a >> (b & 63); break;
    case ASR: r = (a >> 63) ? ~(~a >> (b & 63)) : a >> (b & 63); break;
    case CSEL: r = holds(i.cond, c->nzcv) ? a : b; break;
    case ADR: r = c->pc + i.k; break;
    case LDR: case STR: case LDRB: case STRB: case LDRQ: case STRQ: {
        int write = i.op == STR || i.op == STRB || i.op == STRQ;
        unsigned size = i.op == LDRQ || i.op == STRQ ? 16 : i.op == LDRB || i.op == STRB ? 1 : 8;
        if (i.n == 31 && (c->sp & 15)) return BAD_ADDR;
        uint64_t addr = (i.n == 31 ? c->sp : a) + i.k;
        if (!mapped(c, addr, size, write)) return BAD_ADDR;
        uint8_t *p = c->mem + (addr-BASE);
        dest = dest && !write && size != 16;
        if (size == 16) {
            for (unsigned j = 0; j < size; ++j) {
                if (write) p[j] = c->v[i.d][j];
                else c->v[i.d][j] = p[j];
            }
        } else if (write) put_le(p, size, reg(c, i.d));
        else r = get_le(p, size);
        break;
    }
    case B: case BL: case BCOND: case RET:
        dest = 0;
        if (i.op == BL) c->x[30] = pc;
        if (i.op == RET) pc = a;
        else if (i.op != BCOND || holds(i.cond, c->nzcv)) pc = c->pc + i.k;
        break;
    case SVC: r = service(c); break;
    case VADD4S: case VSUB4S: case VMUL4S: case VAND16B: case VORR16B: case VEOR16B:
        dest = 0;
        for (int j = 0; j < 16; j += 4) {
            uint32_t x = get_le(c->v[i.n]+j, 4), y = get_le(c->v[i.m]+j, 4);
            uint32_t z = i.op == VADD4S ? x+y : i.op == VSUB4S ? x-y : i.op == VMUL4S ? x*y
                       : i.op == VAND16B ? x&y : i.op == VORR16B ? x|y : x^y;
            put_le(c->v[i.d]+j, 4, z);
        }
        break;
    default: return BAD_WORD;
    }
    if (dest) c->x[i.d] = r;
    if (sp_dest) c->sp = r;
    c->pc = pc;
    return c->halted ? EXITED : NEXT;
}

enum Result run(Cpu *c, uint64_t fuel) {
    while (fuel--) {
        uint64_t pos = c->pc - BASE;
        if ((pos & 3) || pos >= c->image_end || pos >= MEMORY) return BAD_PC;
        enum Result r = step(c, get_le(c->mem+pos, 4));
        if (r != NEXT) return r;
    }
    return LIMIT;
}
