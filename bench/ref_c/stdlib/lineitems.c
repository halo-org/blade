#include "lineitems.h"
#include <inttypes.h>

static int64_t field(char **pos, char separator) {
    char *end;
    intmax_t value = strtoimax(*pos, &end, 10);
    check(end != *pos && *end == separator, "invoice field");
    *pos = end + 1;
    return value;
}

uint64_t lineitems_sample(uint64_t h, unsigned seed, unsigned n, unsigned base) {
    char invoice[1024];
    size_t used = 0;
    int64_t total = 0;
    check(n <= 32 && base <= 99999999, "invoice limits");
    for (unsigned i = 0; i < n; ++i) {
        unsigned qty = 1 + (seed + 3*i)%10;
        int64_t price = base + (seed*11 + i*17)%97;
        if ((i+seed)%5 == 0) price = -price;
        int len = snprintf(invoice + used, sizeof invoice - used,
                           "%u\t%" PRId64 "\n", qty, price);
        check(len > 0 && (size_t)len < sizeof invoice - used, "invoice line");
        used += len;
        total += qty*price;
    }
    int len = snprintf(invoice + used, sizeof invoice - used, "%" PRId64 "\n", total);
    check(len > 0 && (size_t)len < sizeof invoice - used, "invoice footer");
    used += len;
    char *pos = invoice;
    int64_t sum = 0;
    for (unsigned i = 0; i < n; ++i) {
        int64_t qty = field(&pos, '\t');
        sum += qty*field(&pos, '\n');
    }
    check(field(&pos, '\n') == sum && pos == invoice + used && sum == total,
          "invoice round trip");
    h = fold(h, (uint64_t)sum);
    for (size_t i = 0; i < used; ++i) h = fold(h, (uint8_t)invoice[i]);
    return h;
}
