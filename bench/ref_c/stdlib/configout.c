#include "configout.h"
#include "settings.h"
#include <inttypes.h>

/* Render the four parsed rows in order. As in config-write, report the
   required length without exposing a partial write on a short buffer. */
static size_t render(const struct options *table, uint8_t *dst, size_t room) {
    const struct option_row *r = table->rows;
    char buf[128];
    int len = snprintf(buf, sizeof buf, "%s=%s\n[%s]\n%s=%" PRIu64 "\n%s=\"%s\"\n%s=%s",
                       r[0].key, r[0].bits ? "true" : "false", r[1].section,
                       r[1].key, r[1].bits, r[2].key, r[2].text,
                       r[3].key, r[3].bits ? "true" : "false");
    check(len > 0 && (size_t)len < sizeof buf, "configuration output");
    if ((size_t)len <= room) memcpy(dst, buf, len);
    return len;
}

uint64_t configout_sample(uint64_t h, unsigned seed, unsigned n, unsigned size) {
    char source[128], section[65] = {0}, text[16] = {0};
    for (unsigned i = 0; i < n; ++i) section[i] = 'a' + (i+seed)%26;
    for (unsigned i = 0; i < size; ++i) text[i] = 'A' + (i+3*seed)%26;
    int len = snprintf(source, sizeof source,
                       "#drop\nb=true\n[%s]\nv=%05u\ns=\"%s\"\nb=false\n", section, seed, text);
    struct options table;
    check(!read_options(&table, source, len, 4, 15) && table.count == 4,
          "configuration input");
    uint8_t out[128];
    memset(out, 165, sizeof out);
    size_t needed = 25 + n + size + (seed < 10 ? 1 : 2);
    for (size_t room = needed-1; room <= needed; ++room) {
        h = fold(h, render(&table, out+1, room));
        for (size_t i = 0; i < sizeof out; ++i) h = fold(h, out[i]);
    }
    return h;
}
