#include "subnets.h"
#include <arpa/inet.h>

/* Serialize first. A partial final byte is the only non-whole-byte mask. */
static size_t octets(struct address a, uint8_t raw[16]) {
    size_t n = a.family == 4 ? 4 : a.family == 6 ? 16 : 0;
    if (!n || a.bits > n*8 || (n == 4 && (a.hi || a.lo > UINT32_MAX))) return 0;
    for (size_t j = 0; j < n; ++j) {
        uint64_t word = j < 8 ? a.lo : a.hi;
        raw[n-1-j] = (uint8_t)(word >> (8*(j%8)));
    }
    size_t full = a.bits / 8;
    if (a.bits%8) raw[full++] &= 0xffu << (8 - a.bits%8);
    memset(raw+full, 0, n-full);
    return n;
}

int covers(struct address subnet, struct address peer) {
    uint8_t a[16], b[16];
    size_t n = octets(subnet, a);
    if (!n || subnet.bits > peer.bits || subnet.family != peer.family || peer.bits > 8*n) return 0;
    peer.bits = subnet.bits;
    return octets(peer, b) == n && !memcmp(a, b, n);
}

size_t print_network(struct address input, uint8_t *out, size_t capacity) {
    uint8_t bytes[16];
    char text[INET6_ADDRSTRLEN + 4];
    size_t n = octets(input, bytes);
    if (!n || !inet_ntop(n == 4 ? AF_INET : AF_INET6, bytes, text, sizeof text)) return 0;
    size_t ip = strlen(text);
    int suffix = snprintf(text+ip, sizeof text-ip, "/%u", input.bits);
    if (suffix <= 0 || (size_t)suffix >= sizeof text-ip || ip+suffix > capacity) return 0;
    memcpy(out, text, ip+suffix);
    return ip+suffix;
}

/* Maintain descending prefix lengths so lookup can stop at the first hit. */
int install(struct policy *p, struct address prefix, unsigned value) {
    uint8_t bytes[16];
    size_t n = octets(prefix, bytes), i = 0;
    if (!n) return 0;
    while (i < p->count && p->entries[i].network.bits >= prefix.bits) {
        struct route *old = p->entries+i;
        if (old->network.bits == prefix.bits && covers(old->network, prefix)) {
            old->value = value;
            return 1;
        }
        ++i;
    }
    if (p->count == p->capacity || p->count == 16) return 0;
    memmove(p->entries+i+1, p->entries+i, (p->count-i)*sizeof *p->entries);
    ++p->count;
    prefix.hi = prefix.lo = 0;
    for (size_t j = 0; j < n; ++j) {
        uint64_t *part = n-j > 8 ? &prefix.hi : &prefix.lo;
        *part = *part*256 + bytes[j];
    }
    p->entries[i] = (struct route){prefix, value};
    return 1;
}

struct route resolve(const struct policy *p, struct address peer) {
    for (size_t i = 0; i < p->count; ++i)
        if (covers(p->entries[i].network, peer)) return p->entries[i];
    return (struct route){0};
}
