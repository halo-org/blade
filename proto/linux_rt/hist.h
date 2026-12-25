#ifndef BLADE_BYTE_HIST_H
#define BLADE_BYTE_HIST_H
#include "rt.h"

/* Four independent lanes avoid serializing updates on repeated bytes. */
static Result histogram(Buffer *in, U64 total[256]) {
    U64 lanes[4][256] = {0};
    U64 size = 0;
    for (;;) {
        Result got = rt_fill(in);
        if (got.error) return got;
        if (!got.value) break;
        const Byte *p = in->data + in->begin;
        U64 n = got.value;
        in->begin = in->end;
        size += n;
        while (n >= 4) {
            ++lanes[0][p[0]];
            ++lanes[1][p[1]];
            ++lanes[2][p[2]];
            ++lanes[3][p[3]];
            p += 4;
            n -= 4;
        }
        while (n--) ++lanes[0][*p++];
    }
    for (unsigned i = 0; i < 256; ++i)
        total[i] = lanes[0][i] + lanes[1][i] + lanes[2][i] + lanes[3][i];
    return (Result){size, 0};
}
#endif
