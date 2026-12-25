#include "loop.h"

// One implicit lane value. Every memory operation must consume its own guard.
const Loop loops[KERNELS] = {
    [SAXPY] = {"saxpy", F32, {CHECK_X, LOAD_X, SCALE, CHECK_Y, ADD_Y, CHECK_Y, STORE_Y}},
    [SUM] = {"sum", U32, {CHECK_X, LOAD_X, SUM_WORD}},
    [COPY] = {"copy", U32, {CHECK_X, LOAD_X, CHECK_Y, STORE_Y}},
    [CLAMP] = {"clamp", U8, {CHECK_X, LOAD_X, CLIP, CHECK_Y, STORE_Y}},
    [ROW_DOT] = {"row_dot", I16, {CHECK_X, LOAD_X, CHECK_Y, DOT_Y}},
};

Facts verify(Contract c) {
    // A unit-step unsigned IV hits n exactly if n is representable. For
    // 0 <= i < n, proving len - n >= 0 suffices for each guarded access.
    bool representable = c.iv_bits == 64 || (c.iv_bits == 32 && c.max_n <= UINT32_MAX);
    bool distinct = c.x.region && c.y.region && c.x.region != c.y.region;
    return (Facts){
        .in_bounds = (c.x.min_len_minus_n >= 0 ? X : 0) |
                     (c.y.min_len_minus_n >= 0 ? Y : 0),
        .y_exclusive = distinct && c.y.unique,
        .iv_nowrap = representable,
        .max_n = c.max_n,
    };
}

static unsigned guard(enum Op op) {
    switch (op) {
    case LOAD_X: return X;
    case ADD_Y: case STORE_Y: case DOT_Y: return Y;
    default: return 0;
    }
}

static enum Result eliminate(const Loop *loop, Facts facts, Plan *out) {
    unsigned pending = 0, used = 0;
    enum Element type = loop->type;
    for (size_t i = 0; i < sizeof(loop->body) / sizeof(loop->body[0]); ++i) {
        enum Op op = loop->body[i];
        if (op == CHECK_X || op == CHECK_Y) {
            if (pending) return INVALID_IR;
            ++out->checks;
            pending = op == CHECK_X ? X : Y;
            if (!(facts.in_bounds & pending)) return NEED_BOUNDS;
            ++out->eliminated;
            continue;
        }
        if (pending != guard(op)) return INVALID_IR;
        pending = 0;
        enum Op prev = used ? out->ops[used - 1] : END;
        if (op == END)
            return prev == STORE_Y || out->reduce ? OK : INVALID_IR;
        if (prev == STORE_Y || out->reduce) return INVALID_IR;
        switch (op) {
        case LOAD_X:
            if (used) return INVALID_IR;
            break;
        case SCALE:
            if (type != F32 || prev != LOAD_X) return INVALID_IR;
            break;
        case ADD_Y:
            if (type != F32 || prev != SCALE) return INVALID_IR;
            break;
        case CLIP:
            if (type != U8 || prev != LOAD_X) return INVALID_IR;
            break;
        case STORE_Y:
            if (!used || type == I16) return INVALID_IR;
            if (!facts.y_exclusive) return NEED_EXCLUSIVE;
            break;
        case SUM_WORD:
            if (type != U32 || prev != LOAD_X) return INVALID_IR;
            out->reduce = true;
            break;
        case DOT_Y:
            if (type != I16 || prev != LOAD_X) return INVALID_IR;
            out->reduce = true;
            break;
        default: return INVALID_IR;
        }
        out->ops[used++] = op;
    }
    return INVALID_IR;
}

enum Result optimize(const Loop *loop, Facts facts, bool avx2, Plan *out) {
    static const unsigned shifts[] = {[F32]=2, [U32]=2, [U8]=0, [I16]=1};
    if ((unsigned)loop->type > I16) return INVALID_IR;
    Plan plan = {.type = loop->type};
    enum Result status = eliminate(loop, facts, &plan);
    if (status != OK) return status;

    // Widen to a 64-bit byte IV. n << shift is an exclusive end; rounding
    // down to full blocks avoids a potentially overflowing n + lanes - 1.
    plan.shift = shifts[loop->type];
    if (!facts.iv_nowrap || facts.max_n > (UINT64_MAX >> plan.shift))
        return NEED_NOWRAP;
    plan.vector_bytes = avx2 ? 32 : 16;
    plan.unroll = 4;
    // AVX arithmetic accepts unaligned memory; SSE2 needs explicit loads.
    if (avx2 && plan.ops[1] == SUM_WORD) {
        plan.ops[0] = SUM_MEM;
        plan.ops[1] = END;
    }
    *out = plan;
    return OK;
}
