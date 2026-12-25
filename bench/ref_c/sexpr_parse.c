#include "bench.h"

enum { size = 10 * 1024 * 1024 };
const struct workload workload = {size, "bytes", UINT64_C(0x0a4d58d31c295137)};
static char source[size];

/* Nodes are pre-ordered; 0 is the null link. Retain source ranges for atoms. */
typedef struct {
    uint32_t start, end, first, next;
} node;
static node ast[size + 1];
static uint32_t cursor, used;

void prepare(void) {
    size_t pos = 0;
    for (unsigned id = 0; size - pos >= 256; ++id) {
        int n = snprintf(source + pos, size - pos,
            "; reduce a list\n(define (fold%u xs acc)\n"
            "  (if (null? xs) (trace \"done: \\\"ok\\\"\" acc)\n"
            "    (fold%u (cdr xs) (+ (car xs) acc))))\n", id, id);
        check(n > 0 && n < 256, "source overflow");
        pos += (size_t)n;
    }
    memset(source + pos, ' ', size - pos);
}

static void skip(void) {
    while (cursor < size) {
        char c = source[cursor];
        if (c == ';') {
            while (cursor < size && source[cursor] != '\n') ++cursor;
        } else if (c == ' ' || c == '\n' || c == '\t') {
            ++cursor;
        } else {
            break;
        }
    }
}

static uint32_t parse(void) {
    uint32_t id = ++used;
    ast[id] = (node){.start = cursor};
    char c = source[cursor++];
    if (c == '(') {
        uint32_t *link = &ast[id].first;
        skip();
        while (cursor < size && source[cursor] != ')') {
            *link = parse();
            link = &ast[*link].next;
            skip();
        }
        check(cursor < size, "unclosed list");
        ++cursor;
    } else if (c == '"') {
        while (cursor < size && source[cursor] != '"') {
            if (source[cursor] == '\\') ++cursor;
            ++cursor;
        }
        check(cursor < size, "unclosed string");
        ++cursor;
    } else {
        check(c != ')', "unexpected close");
        while (cursor < size) {
            char ch = source[cursor];
            if (ch <= ' ' || ch == '(' || ch == ')' || ch == ';' || ch == '"') break;
            ++cursor;
        }
    }
    ast[id].end = cursor;
    return id;
}

void run(void) {
    cursor = used = ast[0].first = 0;
    uint32_t *link = &ast[0].first;
    skip();
    while (cursor < size) {
        *link = parse();
        link = &ast[*link].next;
        skip();
    }
}

uint64_t checksum(void) {
    uint64_t h = used;
    for (uint32_t i = 1; i <= used; ++i) {
        node n = ast[i];
        h = fold(h, ((uint64_t)n.start << 32) | n.end);
        h = fold(h, ((uint64_t)n.first << 32) | n.next);
    }
    return h;
}
