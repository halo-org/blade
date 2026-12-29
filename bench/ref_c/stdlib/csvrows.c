#include "csvrows.h"

enum event { space = 1, field, row, end, malformed };

struct column {
    uint8_t bytes[64];
    size_t used, written, split;
};

/* Scan a whole column. The source position of the first byte that would
   not fit determines the retry point, even for a doubled quote. */
static enum event parse_column(const char *s, size_t n, size_t room,
                               int after_comma, struct column *col) {
    if (!n) return after_comma ? row : end;
    int quoted = s[0] == '"';
    col->used = quoted;
    while (col->used < n) {
        char c = s[col->used];
        if (quoted) {
            if (c == '"') {
                if (++col->used == n || s[col->used] != '"') {
                    quoted = 0;
                    break;
                }
            }
        } else if (c == ',' || c == '\n' || c == '\r' || c == '"') break;
        if (col->written == room) col->split = col->used;
        col->bytes[col->written++] = (uint8_t)c;
        ++col->used;
    }
    if (quoted) return malformed;
    if (col->used == n) return row;
    if (s[col->used] == ',') {
        ++col->used;
        return field;
    }
    if (s[col->used] == '\r') ++col->used;
    if (col->used == n || s[col->used] != '\n') return malformed;
    ++col->used;
    return row;
}

uint64_t csv_prefix(uint64_t h, const char *text, size_t n, size_t room) {
    check(n <= 64, "CSV fixture size");
    int after_comma = 0;
    for (;;) {
        struct column col = {0};
        memset(col.bytes, 165, sizeof col.bytes);
        enum event kind = parse_column(text, n, room, after_comma, &col);
        size_t prior = 0;
        if (col.written > room) {
            h = fold(fold(fold(h, space), col.split), room);
            prior = room;
        }
        h = fold(fold(fold(h, kind), col.used-col.split), col.written-prior);
        for (size_t j = 0; j < sizeof col.bytes; ++j) h = fold(h, col.bytes[j]);
        if (kind == end || kind == malformed) return h;
        after_comma = kind == field;
        text += col.used;
        n -= col.used;
    }
}
