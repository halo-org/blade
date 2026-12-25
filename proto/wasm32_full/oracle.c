/* Build once per reference. Native input preparation and oracle computations
   are outside the Wasm timed region. No reduced-size or synthetic checksums. */
#include <inttypes.h>
#include "../../bench/ref_c/bench.h"
#include SOURCE
#define PUT(array) check(fwrite(array,1,sizeof(array),stdout)==sizeof(array),"input write")
#define READ(array,n) check(fread(array,1,(n),stdin)==(n),"output read")
#ifdef DOT
// Keep 32 running lanes across aligned chunks instead of allocating 800MB.
static void dot_inputs(void) {
    static float a[1000000], b[1000000];
    uint64_t seed = 3;
    for (int chunk = 0; chunk < 100; ++chunk) {
        for (int i = 0; i < 1000000; ++i) {
            uint64_t r = random64(&seed);
            a[i] = ((int)(r & 255) - 128) / 64.0f;
            b[i] = ((int)((r >> 32) & 255) - 128) / 64.0f;
        }
        PUT(a); PUT(b);
    }
}
#endif
int main(int argc, char **argv) {
#ifdef DOT
    if (argc == 1) { dot_inputs(); return 0; }
    uint64_t got = strtoull(argv[1],NULL,10);
    check(got == workload.expected,"dot product mismatch");
#else
    if (argc == 1) {
        prepare();
#if defined(SORT)
        PUT(data);
#elif defined(SHA)
        PUT(input);
#elif defined(TREE)
        PUT(inserts); PUT(queries); PUT(removes);
#elif defined(SAT)
        PUT(formulas);
#else
        PUT(source);
#endif
        return 0;
    }
    unsigned result = (unsigned)strtoul(argv[1],NULL,10);
    (void)result;
#if defined(SORT)
    READ(data,sizeof data);
#elif defined(SHA)
    READ(digest,sizeof digest);
    for (unsigned i = 0; i < 8; ++i) digest[i] = __builtin_bswap32(digest[i]);
#elif defined(TREE)
    prepare(); root = result; READ(found,sizeof found);
#elif defined(SAT)
    prepare();
    for (int i = 0; i < instances; ++i) {
        READ(&sat[i],sizeof sat[i]); READ(states[i].value,sizeof states[i].value);
    }
#elif defined(PARSE)
    used = result; check(used <= size,"AST overflow"); READ(ast,(used+1)*sizeof(node));
#elif defined(SCAN)
    READ(flags,sizeof flags);
#elif defined(MINI)
    length = result; check(length <= sizeof code,"code overflow"); READ(code,length);
#else
#error Missing reference
#endif
    uint64_t got = checksum();
    if (got != workload.expected) {
        fprintf(stderr,"got %016" PRIx64 " expected %016" PRIx64 "\n",got,workload.expected); return 1;
    }
#endif
    printf("%016" PRIx64 "\n",got);
}
