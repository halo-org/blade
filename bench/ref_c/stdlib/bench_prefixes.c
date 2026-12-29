#define _POSIX_C_SOURCE 200809L
#include "prefixes.h"
#include "../timer.h"

enum prefixes_case { octet, mask4, mask6, mapped, widest, padded, compressed,
                     gap, hosts4, hosts6, default4, dual, default6 };

static uint64_t digest(uint64_t h, struct address a) {
    return fold(fold(fold(fold(h, a.family), a.bits), a.hi), a.lo);
}

/* Vary the final octet or prefix length across and beyond valid ranges. */
static struct address parse(enum prefixes_case op, unsigned k) {
    const char *first = "192.0.2.219/", *last = "";
    unsigned number = k%34;
    switch (op) {
    case octet: first = "192.0.2."; number = 128+k; last = "/28"; break;
    case mask6: first = "2001:db8:abcd:1:ffff:ee:abcd:9899/"; number = k%130; break;
    case mapped: first = "::ffff:192.0.2.219/"; number = 96+k%34; break;
    case widest: first = "ffff:ffff:ffff:ffff:ffff:ffff:255.255.255.255/"; number = 100+k%30; break;
    case padded: if (k%2) first = "192.0.2.219/0"; number = k%33; break;
    case compressed: first = "::/"; number = k%130; break;
    case gap: first = k%2 ? "2001:db8::1::2/" : "2001:db8::2/"; number = k%129; break;
    case hosts4: case hosts6: case dual: {
        int wide = op == hosts6 || (op == dual && k%2);
        first = wide ? "::ffff:192.0.2." : "192.0.2.";
        if (k == 256) first = wide ? "::ffff:192.0.3." : "192.0.3.";
        number = k%256;
        last = wide ? "/128" : "/32";
        break;
    }
    case default4: number = k%33; break;
    case default6: first = "::ffff:192.0.2.219/"; number = k%129; break;
    case mask4: break;
    }
    char text[51];
    int n = snprintf(text, sizeof text, "%s%u%s", first, number, last);
    check(n > 0 && (size_t)n < sizeof text, "CIDR fixture length");
    struct address a = {0};
    if (!parse_network(text, &a)) return (struct address){0};
    return a;
}

static uint64_t prefixes(enum prefixes_case op) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 16; ++i) {
        if (op < hosts4) {
            for (unsigned j = 0; j < 16; ++j) h = digest(h, parse(op, 16*i+j));
            continue;
        }
        struct prefix_index t = {0};
        for (unsigned j = 0; j < 258; ++j) {
            struct address a = parse(op, j);
            h = fold(h, prefix_put(&t, a, 258*i+j));
        }
        h = fold(h, t.count);
        for (unsigned j = 0; j < 64; ++j) {
            int wide = op == hosts6 || op == default6 || (op == dual && j%2);
            uint64_t base = wide ? UINT64_C(0xffffc0000200) : UINT64_C(0xc0000200);
            struct address ip = {0, base+(17*i+j)%256, wide ? 6u : 4u, wide ? 128u : 32u};
            if (op == default4 || op == default6) {
                unsigned flip = (31*i+j)%ip.bits;
                ip.lo = base+219;
                if (flip < 64) ip.lo ^= UINT64_C(1) << flip;
                else ip.hi = UINT64_C(1) << (flip-64);
            }
            struct route r = prefix_best(&t, ip);
            h = fold(digest(h, r.network), r.value);
        }
    }
    return h;
}

void bench_prefixes(void) {
    uint64_t start;
    start = now_ns();
    measure("cidr-octet", 16, start, prefixes(octet), 0xd05fbbc6b8b0f801);
    start = now_ns();
    measure("cidr-mask4", 16, start, prefixes(mask4), 0x49176c636885339d);
    start = now_ns();
    measure("cidr-mask6", 16, start, prefixes(mask6), 0x4b94428accb74526);
    start = now_ns();
    measure("cidr-mapped", 16, start, prefixes(mapped), 0xedf924a18fd19523);
    start = now_ns();
    measure("cidr-max-text", 16, start, prefixes(widest), 0xc367a39bbee9eea1);
    start = now_ns();
    measure("cidr-padding", 16, start, prefixes(padded), 0x8f97733d93564ea3);
    start = now_ns();
    measure("cidr-compressed", 16, start, prefixes(compressed), 0x34c704179a34b84);
    start = now_ns();
    measure("cidr-double-gap", 16, start, prefixes(gap), 0xa7567bd538f9ad7e);
    start = now_ns();
    measure("cidr-hosts4", 16, start, prefixes(hosts4), 0x7f2ca33567bb6ab1);
    start = now_ns();
    measure("cidr-hosts6", 16, start, prefixes(hosts6), 0x9b95c78b7b8d3d31);
    start = now_ns();
    measure("cidr-fallback4", 16, start, prefixes(default4), 0xb27767b4d3bb3091);
    start = now_ns();
    measure("cidr-families", 16, start, prefixes(dual), 0x6f7f224fd5b9b4b1);
    start = now_ns();
    measure("cidr-fallback6", 16, start, prefixes(default6), 0xe805640876c427a1);
}
