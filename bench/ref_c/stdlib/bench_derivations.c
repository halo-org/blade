#define _POSIX_C_SOURCE 200809L
#include "reference.h"
#include "../timer.h"

/* Public test inputs only. Enforce the profile's info limit in addition
   to HKDF's 255-block output limit. Compare every guard and output byte. */
static uint64_t derive(int material, int context, unsigned count) {
    uint8_t salt[32], key[128], info[1025], out[8163];
    for (unsigned i = 0; i < sizeof salt; ++i) salt[i] = 255-i;
    for (unsigned i = 0; i < sizeof key; ++i) key[i] = i+17;
    for (unsigned i = 0; i < sizeof info; ++i) info[i] = (13*i) & 255;
    uint64_t h = 1;
    for (unsigned i = 0; i < 32; ++i) {
        key[0] = i;
        memset(out, 165, count+2);
        int ok = context <= 1024 && count <= 255*32;
        if (ok) extract_expand(salt, key, material, info, context, out+1, count);
        h = fold(h, ok);
        for (unsigned j = 0; j < count+2; ++j) h = fold(h, out[j]);
    }
    return h;
}

void bench_derivations(void) {
    uint64_t start;
    start = now_ns();
    measure("derive-byte", 32, start, derive(1, 0, 1), 0xe8b4d8e6a431bd01);
    start = now_ns();
    measure("derive-key31", 32, start, derive(31, 0, 31), 0xba22607c5d0ae38a);
    start = now_ns();
    measure("derive-key32", 32, start, derive(32, 0, 32), 0x50dc0bb86eebebfc);
    start = now_ns();
    measure("derive-key33", 32, start, derive(33, 0, 33), 0xdefbe2dad8f50828);
    start = now_ns();
    measure("derive-pad55", 32, start, derive(55, 22, 63), 0xa46f998f3e80b95e);
    start = now_ns();
    measure("derive-pad56", 32, start, derive(56, 23, 64), 0x4d0fb2e7b2668c65);
    start = now_ns();
    measure("derive-pad63", 32, start, derive(63, 31, 65), 0x249ab8692313f362);
    start = now_ns();
    measure("derive-pad64", 32, start, derive(64, 32, 96), 0x5f0f0f18377d7d1a);
    start = now_ns();
    measure("derive-pad65", 32, start, derive(65, 33, 97), 0xf1ae4bb039de46a9);
    start = now_ns();
    measure("derive-long", 32, start, derive(128, 256, 255), 0xe4a9f7f20553d45f);
    start = now_ns();
    measure("derive-context", 32, start, derive(32, 1024, 128), 0x39f5fa46bca36fed);
    start = now_ns();
    measure("derive-context-over", 32, start, derive(32, 1025, 128), 0xb3e992bf3c9cc901);
    start = now_ns();
    measure("derive-final-block", 32, start, derive(32, 12, 8160), 0x49e5eb9f6e109887);
    start = now_ns();
    measure("derive-limit", 32, start, derive(32, 12, 8161), 0x76fcbd9314fd4d01);
}
