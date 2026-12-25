#include "ir.h"
#include "tv.h"

unsigned symbol_bytes;

/* T27's universal symbolic certificate additionally covers register-only
   leaves. CFGs with nested loops/calls use complete-domain ISA validation. */
void symbolic(const Fn *f, const uint8_t *code, size_t n) {
    if (f->nb != 1) return;
    bool live[NV] = {0};
    live[f->n] = true;
    for (int id = f->n; id; id--) {
        Ins i = f->ins[id];
        if (i.op == CALL || i.op == STORE64 || i.op == LOAD64) return;
        if (live[id]) for (int a = 0; a < 3; a++) live[i.v[a]] = true;
    }
    TvOp ops[NV];
    int map[NV] = {0}, count = 0, reg = 4;
    for (int id = 1; id <= f->n; id++) if (live[id]) {
        Ins i = f->ins[id];
        if (i.op == ARG) { map[id] = i.k; continue; }
        TvOp op = {.a = map[i.v[0]], .b = map[i.v[1]]};
        switch (i.op) {
        case ADD: op.op = TV_ADD; break;
        case SUB: op.op = TV_SUB; break;
        case XOR: op.op = TV_XOR; break;
        case MUL: op.op = TV_MUL; break;
        case RET: op.op = TV_RET; break;
        default: return;
        }
        if (i.op != RET) {
            if (reg >= TV_REGS) return;
            map[id] = op.dst = reg++;
        }
        ops[count++] = op;
    }
    TvMir source = {ops, count};
    TvCode target = {code, n, 0};
    TvCert proof;
    if (tv_prove(source, target, &proof) || tv_check(source, target, &proof))
        reject(0, "tval.symbolic", count, n);
    symbol_bytes = proof.size;
}
