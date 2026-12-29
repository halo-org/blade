#define _POSIX_C_SOURCE 200809L
#include "atoms.h"
#include "../timer.h"

static uint64_t documents(const char *input, size_t limit) {
    uint64_t h = 1;
    size_t len = strlen(input);
    for (size_t i = 0; i < 2048; ++i) {
        size_t pos = 0, depth = 0, end = i % (len + 1);
        for (;;) {
            struct node_span event;
            enum node_kind k = read_node(input, end, limit, &pos, &depth, &event);
            h = fold(fold(h, k), pos);
            if (k >= node_end) break;
            h = fold(fold(h, event.depth), event.begin);
            for (size_t j = event.begin; j < event.end; ++j)
                h = fold(h, (unsigned char)input[j]);
        }
    }
    return h;
}

void bench_atoms(void) {
    uint64_t start;
    start = now_ns();
    measure("sexpr-nested", 2048, start, documents("(sum (f x) (g (h y)))", 4), 0xfbf7080922abe061);
    start = now_ns();
    measure("sexpr-comment", 2048, start, documents("(a ; )\n b) ;top", 4), 0xdd72d1bae2187001);
    start = now_ns();
    measure("sexpr-escapes", 2048, start, documents("(\"one\\ntwo\\\"!\")", 4), 0x642c54c8d8690801);
    start = now_ns();
    measure("sexpr-literal", 2048, start, documents("(\";()\" \"\")", 4), 0x9a44cca6cbeb9ec3);
    start = now_ns();
    measure("sexpr-multi", 2048, start, documents("(a)(b) (c(d))", 4), 0x2236a53d72a8b5bd);
    start = now_ns();
    measure("sexpr-roots", 2048, start, documents("1 2 three #value ()", 4), 0xdd1e7d77ab496175);
    start = now_ns();
    measure("sexpr-list", 2048, start, documents("((a) (b c)", 4), 0x7a82d4b14b858fa7);
    start = now_ns();
    measure("sexpr-nesting", 2048, start, documents("((((((((x))))))))", 4), 0x87c26887c691782d);
    start = now_ns();
    measure("sexpr-zero", 2048, start, documents("(a b)", 0), 0xb437bdb131df3ee1);
    start = now_ns();
    measure("sexpr-escape", 2048, start, documents("\"bad\\v\"", 4), 0x6f09b0ce43ac6a01);
    start = now_ns();
    measure("sexpr-quote", 2048, start, documents("(word \"unfinished", 4), 0x730088d24c665f7d);
    start = now_ns();
    measure("sexpr-extra", 2048, start, documents("(x y))", 4), 0x809392c977528fe4);
    start = now_ns();
    measure("sexpr-gap", 2048, start, documents("\"hi\"x", 4), 0xda89efe4a42c883a);
    start = now_ns();
    measure("sexpr-adjacent", 2048, start, documents("(key\"value\")", 4), 0xfbfd7935e4158975);
}
