#include "wire.h"
#include <arpa/inet.h>

static uint64_t prefix(uint64_t x, unsigned width, unsigned bits) {
    return bits ? x & (UINT64_MAX << (width - bits)) : 0;
}

static struct address network(struct address a, unsigned bits) {
    a.bits = bits;
    if (a.family == 4) a.lo = prefix(a.lo, 32, bits);
    else if (bits > 64) a.lo = prefix(a.lo, 64, bits - 64);
    else {
        a.hi = prefix(a.hi, 64, bits);
        a.lo = 0;
    }
    return a;
}

int parse_network(const char *text, struct address *result) {
    char host[INET6_ADDRSTRLEN];
    const char *slash = strchr(text, '/');
    if (!slash || (size_t)(slash - text) >= sizeof host) return 0;
    memcpy(host, text, slash - text);
    host[slash - text] = 0;
    const char *p = slash + 1;
    if (!*p || (p[0] == '0' && p[1])) return 0;
    unsigned bits = 0;
    for (; *p; ++p) {
        if (*p < '0' || *p > '9') return 0;
        bits = bits*10 + (unsigned)(*p - '0');
        if (bits > 128) return 0;
    }
    int wide = strchr(host, ':') != NULL;
    uint8_t raw[16];
    if ((!wide && bits > 32) || inet_pton(wide ? AF_INET6 : AF_INET, host, raw) != 1)
        return 0;
    struct address a = {0, 0, wide ? 6u : 4u, bits};
    if (wide) for (unsigned i = 0; i < 8; ++i) a.hi = a.hi*256 + raw[i];
    for (unsigned i = wide ? 8 : 0; i < (wide ? 16u : 4u); ++i) a.lo = a.lo*256 + raw[i];
    *result = network(a, bits);
    return 1;
}

struct route lookup(const struct route *routes, size_t n, struct address ip) {
    struct route best = {0};
    for (size_t i = 0; i < n; ++i) {
        struct address net = routes[i].network;
        if (net.family != ip.family || (best.value && net.bits <= best.network.bits)) continue;
        struct address key = network(ip, net.bits);
        if (key.hi == net.hi && key.lo == net.lo) best = routes[i];
    }
    return best;
}

/* One uncompressed IN A record. Keep the length octets and root label in
   the owner, as the parser workload samples that wire representation. */
int dns_read(const uint8_t *s, size_t n, struct dns_answer *answer) {
    size_t i = 0;
    for (;;) {
        if (i == n || i >= sizeof answer->owner) return 0;
        uint8_t len = s[i];
        answer->owner[i++] = len;
        if (!len) break;
        if (len > 63 || len > n - i || len > sizeof answer->owner - i) return 0;
        memcpy(answer->owner + i, s + i, len);
        i += len;
    }
    if (n - i != 14 || s[i] || s[i+1] != 1 || s[i+2] || s[i+3] != 1 ||
        s[i+8] || s[i+9] != 4) return 0;
    answer->size = i;
    answer->ttl = (uint32_t)s[i+4] << 24 | (uint32_t)s[i+5] << 16 |
                  (uint32_t)s[i+6] << 8 | s[i+7];
    memcpy(answer->address, s + i + 10, 4);
    return 1;
}
