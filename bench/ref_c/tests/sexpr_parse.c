#include "../sexpr_parse.c"
#include "cases.h"

_Static_assert(sizeof(node) == 16, "four u32 fields");

static void exercise(void) {
    feed(source, size);
    run();
    check(cursor == size && used <= size, "parse extent");
    for (uint32_t i = 1; i <= used; ++i) {
        node n = ast[i];
        check(n.start < n.end && n.end <= size, "node span");
        if (n.first) {
            check(n.first == i + 1 && n.first <= used, "first child link");
            check(source[n.start] == '(' && source[n.end - 1] == ')', "list extent");
            check(ast[n.first].start > n.start && ast[n.first].end < n.end, "child span");
        }
        if (n.next) {
            check(n.next > i && n.next <= used, "sibling link");
            check(ast[n.next].start >= n.end, "overlapping siblings");
        }
    }
    observe(ast, (used + 1) * sizeof *ast);
}

int main(int argc, char **argv) {
    begin_cases(argc, argv);
    const char *text = "; skip\n(f (g) () \"a;)\\\"b\") x";
    memset(source, ' ', size);
    memcpy(source, text, strlen(text));
    exercise();
    check(cursor == size && used == 7, "parse length");
    check(ast[0].first == 1 && ast[1].next == 7 && !ast[7].next, "siblings");
    check(ast[1].first == 2 && ast[2].next == 3 && ast[3].first == 4, "nesting");
    check(ast[3].next == 5 && !ast[5].first && ast[5].next == 6, "empty list");
    check(ast[6].end - ast[6].start == 8 && source[ast[7].start] == 'x', "span");

    memset(source, '\t', size);
    memcpy(source + size - 6, ";(skip", 6);
    exercise();
    check(!used && !ast[0].first, "comment at EOF");

    /* The native parser has sixteen open-list slots. Mix lists up to that
       limit with escaped strings, comments, empty nodes and long chains. */
    uint64_t seed = 31;
    const char *tokens[] = {"atom ", "()", "\"\"", ";)\"\n", "\"\\\\\"", "\"\\\"\"", "\t", "(a(b)c)"};
    memset(source, ' ', size);
    size_t pos = 0;
    for (unsigned group = 0; group < 4096; ++group) {
        size_t depth = group ? random64(&seed) % 15 : 16;
        memset(source + pos, '(', depth);
        pos += depth;
        for (int i = 0; i < 8; ++i) {
            const char *t = group ? tokens[random64(&seed) % 8] : "x ";
            memcpy(source + pos, t, strlen(t));
            pos += strlen(t);
        }
        memset(source + pos, ')', depth);
        pos += depth;
    }
    memcpy(source + size - 4, "last", 4);
    exercise();
    check(used > 16 && ast[used].start == size - 4 && ast[used].end == size, "last atom");
    finish_cases();
}
