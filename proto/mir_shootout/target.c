#include "mir.h"

Code machine(Id n) {
    return (Code){ .cap = 5 * n, .regs = n, .ins = alloc(5 * n, sizeof(Inst)),
                   .labels = alloc(n + 1, sizeof(Id)) };
}

void emit(Code *m, Opcode op, Id dst, Id src) {
    CHECK(m->len < m->cap && dst <= m->regs);
    if (op == LABEL) m->labels[dst] = m->len;
    m->ins[m->len++] = (Inst){ op, dst, src };
}

void select_op(Code *m, Id dst, Expr e) {
    switch (e.op) {
    case DEAD: break;
    case X: emit(m, MOV_X, dst, 0); break;
    case Y: emit(m, MOV_Y, dst, 0); break;
    case LIT: emit(m, MOV_IMM, dst, e.a); break;
    case XOR: case AND: case ADD:
        emit(m, MOV, dst, e.a);
        emit(m, e.op == XOR ? XOR32 : e.op == AND ? AND32 : ADD32, dst, e.b);
        if (e.op == ADD) emit(m, JC_TRAP, 0, 0);
        break;
    case LOAD:
        emit(m, CMP_LEN, e.a, 0);
        emit(m, JAE_TRAP, 0, 0);
        emit(m, MOV_MEM, dst, e.a);
        break;
    case RET: emit(m, RETURN, e.a, 0); break;
    default: abort();
    }
}

void dump_code(const Code *m) {
    static const char *const fmt[] = {
        "L%u:", "  mov v%u, edi", "  mov v%u, esi", "  mov v%u, %u",
        "  mov v%u, v%u", "  xor v%u, v%u", "  and v%u, v%u", "  add v%u, v%u",
        "  jc trap", "  cmp v%u, len", "  jae trap", "  mov v%u, [table + 4*v%u]",
        "  test v%u, v%u", "  jz L%u", "  jmp L%u", "  mov eax, v%u\n  ret"
    };
    for (Id i = 0; i < m->len; ++i) {
        Inst x = m->ins[i];
        printf(fmt[x.op], x.dst, x.src);
        putchar('\n');
    }
    puts("trap: ud2");
}

Result execute(const Code *m, Input in) {
    uint32_t *r = alloc(m->regs + 1, sizeof *r);
    bool carry = false, zero = false;
    Result result = {0};
    for (Id pc = 0; pc < m->len; ++pc) {
        Inst i = m->ins[pc];
        Id a = i.dst, b = i.src;
        switch (i.op) {
        case LABEL: break;
        case MOV_X: r[a] = in.x; break;
        case MOV_Y: r[a] = in.y; break;
        case MOV_IMM: r[a] = b; break;
        case MOV: r[a] = r[b]; break;
        case XOR32: r[a] ^= r[b]; break;
        case AND32: r[a] &= r[b]; break;
        case ADD32: {
            uint64_t wide = (uint64_t)r[a] + r[b];
            carry = wide >> 32;
            r[a] = (uint32_t)wide;
            break;
        }
        case JC_TRAP: if (carry) goto done; break;
        case CMP_LEN: carry = r[a] < in.len; break;
        case JAE_TRAP: if (!carry) goto done; break;
        case MOV_MEM: CHECK(r[b] < in.len); r[a] = in.table[r[b]]; break;
        case TEST: zero = !(r[a] & r[b]); break;
        case JZ: if (!zero) break;
            // fall through
        case JMP:
            CHECK(m->labels[a] > pc && m->ins[m->labels[a]].dst == a);
            pc = m->labels[a];
            break;
        case RETURN: result = (Result){true, r[a]}; goto done;
        }
    }
    abort();
done:
    free(r);
    return result;
}

void free_code(Code *m) {
    free(m->ins);
    free(m->labels);
}
