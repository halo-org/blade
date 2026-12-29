#define _POSIX_C_SOURCE 200809L
#include "reference.h"
#include "../timer.h"

enum lz_case { tiny, literal_limit, match_limit, periodic, pack_room, round_trip,
               repeat, distance, half_match, trailing, length, literal_cut, unpack_room };

static uint64_t observe(uint64_t h, unsigned status, size_t len, const uint8_t *data) {
    h = fold(fold(h, status), len);
    for (size_t j = 0; j < 260; ++j) h = fold(h, data[j]);
    return h;
}

static uint64_t lzblocks(enum lz_case op) {
    uint64_t h = 1;
    uint8_t raw[260], wire[260];
    for (unsigned i = 0; i < 1024; ++i) {
        size_t bytes, cap = sizeof raw;
        memset(wire, 0xcc, sizeof wire);
        if (op <= round_trip) {
            size_t n = 181+i%70, period = 1+i%31;
            switch (op) {
            case tiny: n = i%9; break;
            case literal_limit: n = 123+i%13; period = 256; break;
            case match_limit: n = 128+i%12; period = 1+i%5; break;
            case pack_room: cap = i%44; break;
            default: break;
            }
            for (size_t j = 0; j < n; ++j) raw[j] = i+37*(j%period);
            if (op == periodic) raw[n/2] ^= 0x80;
            bytes = pack(raw, n, wire, cap);
            /* These blocks fit the format, so zero can only mean no space. */
            h = observe(h, !bytes, bytes, wire);
            if (op != round_trip) continue;
        } else {
            unsigned prefix = 4+i%23, run = 4+i%128;
            wire[0] = prefix+run;
            wire[1] = 0;
            wire[2] = prefix-1;
            for (unsigned j = 0; j < prefix; ++j) wire[3+j] = i+17*j;
            bytes = prefix+6;
            wire[bytes-3] = 124+run;
            wire[bytes-2] = 1+i%prefix;
            wire[bytes-1] = 0;
            switch (op) {
            case distance: wire[bytes-2] = i%2 ? 0 : prefix+1; break;
            case half_match: bytes -= i%3; break;
            case trailing: bytes += 1+i%4; break;
            case length: wire[0] += i%2 ? 1 : -1; break;
            case literal_cut:
                wire[bytes-3] = run-1;
                bytes = prefix+4+i%run;
                break;
            case unpack_room: cap = prefix+run-2+i%5; break;
            default: break;
            }
        }
        memset(raw, 0xa5, sizeof raw);
        size_t n = unpack(wire, bytes, raw, cap);
        size_t advertised = wire[0]+256u*wire[1];
        unsigned status = n == SIZE_MAX ? (advertised > cap ? 1 : 3) : 0;
        h = observe(h, status, status ? 0 : n, raw);
    }
    return h;
}

void bench_lzblocks(void) {
    uint64_t start;
    start = now_ns();
    measure("lz-tiny", 1024, start, lzblocks(tiny), 0xa8926d7413ca4962);
    start = now_ns();
    measure("lz-literal-limit", 1024, start, lzblocks(literal_limit), 0x2ecea179e8468ac6);
    start = now_ns();
    measure("lz-match-limit", 1024, start, lzblocks(match_limit), 0xff9f3e4a8114321a);
    start = now_ns();
    measure("lz-periodic", 1024, start, lzblocks(periodic), 0xeedf83d119a918c0);
    start = now_ns();
    measure("lz-pack-room", 1024, start, lzblocks(pack_room), 0x50298e7df61096c8);
    start = now_ns();
    measure("lz-round-trip", 1024, start, lzblocks(round_trip), 0x6c2e902377be4e41);
    start = now_ns();
    measure("lz-repeat-gap", 1024, start, lzblocks(repeat), 0xbba73765d4873658);
    start = now_ns();
    measure("lz-bad-distance", 1024, start, lzblocks(distance), 0xfcb41a630e333655);
    start = now_ns();
    measure("lz-half-match", 1024, start, lzblocks(half_match), 0x4af830c085847871);
    start = now_ns();
    measure("lz-trailing", 1024, start, lzblocks(trailing), 0x4de396fd19422c00);
    start = now_ns();
    measure("lz-declared-size", 1024, start, lzblocks(length), 0x9601c3a5811b30f1);
    start = now_ns();
    measure("lz-literal-cut", 1024, start, lzblocks(literal_cut), 0xa1c600c8ad9a6810);
    start = now_ns();
    measure("lz-unpack-room", 1024, start, lzblocks(unpack_room), 0x7d47e8ffb50b21b6);
}
