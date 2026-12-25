"""Adapt the S1 corpus evaluator to ref_c's prepare/run/checksum ABI.

This is the existing test lowering via C, not the self-hosted compiler. Keep
all workload code in the .blade files and only identify timing boundaries here.
"""
from . import check

# Parameter storage lengths, first timed statement, first checksum statement.
# A ref (pointer to one structure) uses an array of length one.
SHAPES = {
    'quicksort': ((1000000,), 2, 3),
    'sha256': ((67108864, 8), 1, 9),
    'byte_scan': ((67108864, 67108864), 0, 1),
    'sexpr_parse': ((10485760, 10485761, 1), 0, 4),
    'btree_ops': ((1, 71431, 500000, 500000, 500000, 500000), 4, 9),
    'simd_dot': ((100000000, 100000000), 2, 12),
    'sat_tiny': ((18000, 8, 8), 0, 1),
    'mini_compile': ((1200000, 300000), 0, 4),
}

# Only freestanding headers are available on wasm32. Reuse the exact PRNG,
# fold and S1 intrinsics. Do not link a C reference workload into either image.
def support():
    bench = (check.REF / 'bench.h').read_text()
    oracle = (check.HERE / 'oracle.h').read_text()
    return '''
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
static inline void check(int ok, const char *msg) { if (!ok) __builtin_trap(); }
void *memcpy(void *dst, const void *src, size_t n) {
    for (size_t i=0; i<n; ++i) ((uint8_t*)dst)[i]=((const uint8_t*)src)[i];
    return dst;
}
void *memset(void *dst, int c, size_t n) {
    for (size_t i=0; i<n; ++i) ((uint8_t*)dst)[i]=c;
    return dst;
}
int memcmp(const void *x, const void *y, size_t n) {
    const uint8_t *a=x, *b=y;
    for (size_t i=0; i<n; ++i) if (a[i]!=b[i]) return a[i]-b[i];
    return 0;
}
''' + bench[bench.index('static inline uint64_t random64'):bench.rindex('#endif')] + \
        oracle[oracle.index('typedef uint8_t u8;'):]


def lower(path, reference, wasm):
    name = path.stem
    lengths, start, stop = SHAPES[name]
    module = check.read(path.read_text())
    evaluator = check.Evaluator(module)
    lines = [f'#define TEST_{name}', support() if wasm else '#include "oracle.h"']
    benchmark, = [d for d in module[4:] if d[1] == 'benchmark']
    for d in module[4:]:
        if d is not benchmark:
            lines.extend(evaluator.definition(d))
    lines.append(next(evaluator.definition(benchmark)))  # SPEC_RESULT
    lines.append(f'_Static_assert(SPEC_RESULT == UINT64_C(0x{reference["checksum"]}), "spec");')
    if not wasm:
        unit = reference['unit'].removesuffix('/s')
        lines.append(f'const struct workload workload={{{reference["items"]},"{unit}",SPEC_RESULT}};')
    params = benchmark[2][1:]
    for (arg, (_, typ)), size in zip(params, lengths, strict=True):
        lines.append(f'static {typ} {arg}[{size}];')
    body = benchmark[-1][1:]
    setup, run, checksum = body[:start], body[start:stop], body[stop:]
    if 'prepare' in evaluator.functions:
        setup.insert(0, ['call', 'prepare', params[0][0]])
    if name == 'sat_tiny':
        # The source interleaves solve and model hashing. Separate the two
        # loops over disjoint solver states so only solve is on the clock.
        init, loop, result = body
        _, state, solve, save, *hashing = loop[-1]
        run = [[*loop[:-1], ['body', state, solve, save]]]
        ok = ['let', 'ok', ['at', 'verdict', 'i']]
        checksum = [init, [*loop[:-1], ['body', state, ok, *hashing]], result]
    elif name == 'mini_compile':
        lines.append('static u32 emitted;')
        run.append(['set!', 'emitted', 'q'])
        checksum.insert(0, ['let', 'q', 'emitted'])
    elif name == 'simd_dot':
        lines.append('static u64 reduction;')
        result, = checksum
        run.append(['set!', 'reduction', result[1]])
        checksum = [['return', 'reduction']]
    for func, statements in [('void prepare', setup), ('void run', run), ('u64 checksum', checksum)]:
        lines.append(func + '(void) ' + evaluator.statement(['body', *statements]))
    return '\n'.join(lines) + '\n'
