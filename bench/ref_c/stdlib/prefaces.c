#include "prefaces.h"

enum status { ok = 0, protocol = 1, flow = 3, frame_size = 6, more = 16, space = 17 };

static uint32_t word(const uint8_t *p) {
    return (uint32_t)p[0]<<24 | (uint32_t)p[1]<<16 | (uint32_t)p[2]<<8 | p[3];
}

static enum status validate(const uint8_t *body, size_t n, int client) {
    for (size_t i = 0; i < n; i += 6) {
        unsigned id = 256*body[i] + body[i+1];
        uint32_t value = word(body+i+2);
        switch (id) {
        case 2: if (value > (unsigned)client) return protocol; break;
        case 4: if (value > INT32_MAX) return flow; break;
        case 5: if (value < 16384 || value > 0xffffff) return protocol; break;
        }
    }
    return ok;
}

/* The first frame is always available in full to this oracle. Evaluate
   each cumulative prefix independently rather than resuming a decoder. */
uint64_t settings_trace(uint64_t h, const uint8_t *wire, size_t n, int client,
                        size_t split, size_t room) {
    static const char magic[] = "PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n";
    size_t prefix = client ? sizeof magic-1 : 0, head = prefix+9;
    check(n >= head && !memcmp(wire, magic, prefix), "SETTINGS preface");
    const uint8_t *header = wire + prefix;
    size_t size = word(header) >> 8;
    uint32_t stream = word(header+5) & INT32_MAX;
    unsigned flags = header[4];
    uint8_t payload[12];
    check(size == n-head && size <= sizeof payload, "SETTINGS fixture size");
    size_t prior = 0, used = 0;
    for (unsigned pass = 0; pass < 2; ++pass) {
        size_t available = pass ? n : split;
        size_t capacity = pass ? sizeof payload : room;
        size_t consumed = available < head ? available : head;
        enum status status = more;
        if (available >= head) {
            if (stream || header[3] != 4) status = protocol;
            else if (size%6 || ((flags & 1) && size)) status = frame_size;
            else if (flags & 1) status = protocol;
            else if (capacity < size) status = space;
            else {
                used = available - head;
                consumed += used;
                if (used == size) status = validate(wire+head, size, client);
            }
        }
        memset(payload, 165, sizeof payload);
        memcpy(payload, wire+head, used);
        h = fold(fold(h, consumed-prior), status);
        h = fold(h, status == more ? protocol : status);
        for (size_t j = 0; j < sizeof payload; ++j) h = fold(h, payload[j]);
        if (status != more && status != space) break;
        prior = consumed;
    }
    return fold(fold(fold(fold(h, flags), stream), size), used);
}
