#ifndef BLADE_LOOP_H
#define BLADE_LOOP_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum Kernel { SAXPY, SUM, COPY, CLAMP, ROW_DOT, KERNELS };
typedef uint32_t (*KernelFn)(void *y, const void *x, size_t n, float a);
extern const KernelFn plain[KERNELS], native[KERNELS];

enum Element { F32, U32, U8, I16 };
enum Op { END, CHECK_X, CHECK_Y, LOAD_X, SCALE, ADD_Y, CLIP, STORE_Y,
          SUM_WORD, DOT_Y, SUM_MEM };

typedef struct {
    const char *name;
    enum Element type;
    enum Op body[10];
} Loop;
extern const Loop loops[KERNELS];

// Verifier interface. Facts quantify over all iterations, not sample inputs.
enum Slice { X = 1, Y = 2 };
typedef struct {
    unsigned region;         // nonzero allocation identity from borrow checking
    bool unique;
    int64_t min_len_minus_n; // lower bound inferred from affine slice type
} Borrow;

typedef struct {
    Borrow x, y;
    unsigned iv_bits;
    uint64_t max_n;
} Contract;

typedef struct {
    unsigned in_bounds;       // i < len(slice) for all i in [0,n)
    bool y_exclusive;         // no other live borrow intersects writable Y
    bool iv_nowrap;           // source induction never wraps
    uint64_t max_n;           // proven upper bound for n
} Facts;
Facts verify(Contract);

typedef struct {
    enum Element type;
    enum Op ops[10];
    unsigned checks, eliminated;
    unsigned shift, vector_bytes, unroll;
    bool reduce;
} Plan;

enum Result { OK, INVALID_IR, NEED_BOUNDS, NEED_EXCLUSIVE, NEED_NOWRAP };
enum Result optimize(const Loop *, Facts, bool avx2, Plan *);

typedef struct {
    void *address;
    size_t bytes;
    KernelFn run;
} Code;
Code lower(const Plan *);
void destroy(Code);
#endif
