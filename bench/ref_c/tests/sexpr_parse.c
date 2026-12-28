#include "../sexpr_parse.c"
#include "cases.h"

_Static_assert(sizeof(node) == 16, "four u32 fields");

static void exercise(size_t bytes) {
    feed(source + size - bytes, bytes);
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

/* Keep malformed cases in separate processes. The C parser reports the
   first error via check(), whereas read_all leaves the reader reset. */
static void malformed(const char *name) {
    const char *text = NULL;
    if (!strcmp(name, "close")) text = "(ok);)\n)";
    if (!strcmp(name, "list")) text = "(a(b) ; )";
    if (!strcmp(name, "depth")) text = "(((((((((((((((((x";
    if (!strcmp(name, "string")) text = "(x) \"still open";
    if (!strcmp(name, "escape")) text = "\"trailing\\";
    if (!strcmp(name, "quote")) text = "\"escaped\\\"";
    check(text != NULL, "unknown error case");
    memset(source, ' ', size);
    memcpy(source + size - strlen(text), text, strlen(text));
    feed(source, sizeof source);
    finish_cases();
    run();
}

static void boundaries(void) {
    /* Each forest ends on the final byte. Alternate odd and even runs of
       backslashes before quotes, including a quote that starts a sibling. */
    for (unsigned depth = 0; depth <= 16; ++depth) {
        size_t p = size;
        memset(source, '\n', size);
        memset(source + (p -= depth), ')', depth);
        for (unsigned n = 0; n <= 32; ++n) {
            source[--p] = '"';
            if (n % 2) source[--p] = '"';
            memset(source + (p -= n), '\\', n);
            source[--p] = '"';
        }
        memset(source + (p -= depth), '(', depth);
        const char *comment = "; (ignore)\";\\\n";
        memcpy(source + p - strlen(comment), comment, strlen(comment));
        check(size - p + strlen(comment) <= 1024, "forest exceeds suffix");
        exercise(1024);
        check(used == depth + 33 && ast[depth ? 1 : used].end == size, "EOF forest");
    }
}

int main(int argc, char **argv) {
    if (argc == 3) {
        begin_cases(2, argv);
        malformed(argv[2]);
        return 0;
    }
    begin_cases(argc, argv);
    const char *text = "; skip\n(f (g) () \"a;)\\\"b\") x";
    memset(source, ' ', size);
    memcpy(source, text, strlen(text));
    exercise(size);
    check(cursor == size && used == 7, "parse length");
    check(ast[0].first == 1 && ast[1].next == 7 && !ast[7].next, "siblings");
    check(ast[1].first == 2 && ast[2].next == 3 && ast[3].first == 4, "nesting");
    check(ast[3].next == 5 && !ast[5].first && ast[5].next == 6, "empty list");
    check(ast[6].end - ast[6].start == 8 && source[ast[7].start] == 'x', "span");

    memset(source, '\t', size);
    memcpy(source + size - 6, ";(skip", 6);
    exercise(size);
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
    exercise(size);
    check(used > 16 && ast[used].start == size - 4 && ast[used].end == size, "last atom");
    boundaries();
    finish_cases();
}
