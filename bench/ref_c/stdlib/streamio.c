#include "streamio.h"

static size_t available(size_t chunk, size_t limit, size_t pos) {
    size_t n = chunk < limit ? chunk : limit;
    return n < 72-pos ? n : 72-pos;
}

/* Copy whole spans. A failed channel preserves its original position
   and destination until the next round, when all channels can proceed. */
uint64_t streamio_sample(uint64_t h, unsigned seed, uint64_t chunk, uint64_t faults) {
    uint8_t src[72], buf[19] = {0}, out[72], err[72];
    for (unsigned i = 0; i < sizeof src; ++i) src[i] = (uint8_t)(seed+17*i);
    memset(out, 90, sizeof out);
    memset(err, 165, sizeof err);
    size_t ip = seed % 73, op = ip, ep = ip;
    for (unsigned i = 0; i < 2; ++i) {
        size_t in = (faults & 1) ? 0 : available(chunk, 16, ip);
        size_t bytes = (faults & 2) ? 0 : available(chunk, 65, op);
        size_t diag = (faults & 4) ? 0 : available(chunk, 65, ep);
        memcpy(buf, src+ip, in);
        memcpy(out+op, src, bytes);
        memcpy(err+ep, src+3, diag);
        ip += in;
        op += bytes;
        ep += diag;
        h = fold(h, (faults & 1) ? UINT64_MAX : in);
        h = fold(h, (faults & 2) ? UINT64_MAX : bytes);
        h = fold(h, (faults & 4) ? UINT64_MAX : diag);
        h = fold(fold(fold(h, ip), op), ep);
        for (size_t j = 0; j < sizeof buf; ++j) h = fold(h, buf[j]);
        for (size_t j = 0; j < sizeof out; ++j) h = fold(h, out[j]);
        for (size_t j = 0; j < sizeof err; ++j) h = fold(h, err[j]);
        faults = 0;
    }
    return h;
}
