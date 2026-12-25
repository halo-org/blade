#ifndef BLADE_K2_H
#define BLADE_K2_H

#include <stddef.h>
#include <stdint.h>

/* Each command creates one slot, starting at 3. Slots 1 and 2 are
 * bool and ind. A byte opcode is followed by LE16 operands:
 * n = literal name, t = type, e = term, p = theorem. All references
 * point backward. Gaps, truncation and trailing bytes are errors. */
enum k2_op {
    K_TVAR = 1, K_ARROW, K_VAR, K_EQC, K_APP, K_LAM, K_DEF, K_GOAL,
    K_UNFOLD, K_REFL, K_TRANS, K_MK_COMB, K_ABS, K_BETA, K_ASSUME,
    K_EQ_MP, K_DEDUCT_ANTISYM, K_INST, K_INST_TYPE,
    K_LIMIT
};

#define K2_FORMATS {"", "n", "tt", "nt", "t", "ee", "ee", "e", "e",                     "e", "e", "pp", "pp", "ep", "e", "e", "pp", "pp", "pee", "ptt"}

enum { K_BOOL = 1, K_IND = 2, K_CAP = 65536, K_DEPTH = 256 };
typedef uint16_t k2_id;
struct k2_node {
    k2_id op, a, b, type, depth, next;
    uint8_t closed, ground;
};
struct k2_slot {
    uint64_t assumptions;
    k2_id value;
    char kind;
};
struct k2_arena {
    struct k2_node node[K_CAP];
    struct k2_slot slot[K_CAP];
    k2_id buckets[K_CAP], assumptions[64];
    uint32_t count, used, fuel, steps;
};

/* Pin the entire statement externally, including any definitions and
 * its final GOAL instruction. The proof may not extend this signature.
 * Success means the last theorem has that goal and no assumptions.
 * The caller owns the scratch arena. No heap or global mutable state. */
int k2_check(struct k2_arena *arena, const uint8_t *statement, size_t ns,
             const uint8_t *proof, size_t np);

#endif
