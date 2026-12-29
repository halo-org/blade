#define _POSIX_C_SOURCE 200809L
#include "settings.h"
#include "../timer.h"

static uint64_t settings(const char *source, unsigned slots, unsigned pool) {
    size_t len = strlen(source);
    struct options table;
    uint64_t h = 1;
    for (unsigned i = 0; i < 1024; ++i) {
        size_t n = i % 2 == 0 ? i/2 % (len+1) : len;
        h = fold(h, read_options(&table, source, n, slots, pool));
        h = fold(fold(h, table.count), table.used);
        h = fold(h, option_index(&table, "net", "port"));
        for (size_t j = 0; j < table.count; ++j) {
            const struct option_row *r = &table.rows[j];
            h = fold(fold(h, r->kind), r->bits);
            for (const char *p = r->text; *p; ++p) h = fold(h, (unsigned char)*p);
        }
    }
    return h;
}

void bench_settings(void) {
    uint64_t start;
    start = now_ns();
    measure("cfg-max", 1024, start, settings("u=18446744073709551615", 8, 64), 0x5b5a4daf44e7693f);
    start = now_ns();
    measure("cfg-min", 1024, start, settings("i=-9223372036854775808", 8, 64), 0x2c5bcc19ee40c4e5);
    start = now_ns();
    measure("cfg-overflow", 1024, start,
            settings("u=18446744073709551616", 8, 64), 0xb8d76b3e4ef239c7);
    start = now_ns();
    measure("cfg-underflow", 1024, start,
            settings("i=-9223372036854775809", 8, 64), 0x713e94755e68fa7d);
    start = now_ns();
    measure("cfg-zero", 1024, start, settings("z=-000\nu=00000", 8, 64), 0x6677c15f930bd560);
    start = now_ns();
    measure("cfg-bool", 1024, start, settings("a=false\nb=true", 8, 64), 0xb1f3c9bb9ae563b8);
    start = now_ns();
    measure("cfg-sections", 1024, start,
            settings("[log]\nport=1\n[net]\nport=80\n[log]\ntrace=true", 8, 64), 0xd0a80f9760dd47a4);
    start = now_ns();
    measure("cfg-repeated", 1024, start,
            settings("[net]\nport=53\n[log]\nport=443\n[net]\nport=80", 8, 64), 0x56e9c39aa9226382);
    start = now_ns();
    measure("cfg-comments", 1024, start,
            settings("# section\n[net]\n# default\nport=1234", 8, 64), 0x5e5186a8e24d2fe1);
    start = now_ns();
    measure("cfg-bytes", 1024, start, settings("k=\";=:#\"\nname=\"\"", 8, 64), 0x2a86cb13f14b6598);
    start = now_ns();
    measure("cfg-rows-full", 1024, start, settings("a=1\nb=2\nc=3", 2, 64), 0x41f0812ded04ebe);
    start = now_ns();
    measure("cfg-pool-full", 1024, start, settings("a=\"AB\"\nb=\"cd\"", 8, 3), 0xa3e73cebd55ad170);
    start = now_ns();
    measure("cfg-exact", 1024, start,
            settings("[net]\nport=65535\nx=\"long\"", 2, 4), 0xd81c88774cf6e672);
    start = now_ns();
    measure("cfg-syntax", 1024, start, settings("[net]\nport=+1", 8, 64), 0x54c339719f13c180);
}
