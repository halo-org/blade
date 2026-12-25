#include "../sexpr_parse.c"

int main(void) {
    const char *text = "; skip\n(f (g) () \"a;)\\\"b\") x";
    memset(source, ' ', size);
    memcpy(source, text, strlen(text));
    run();
    check(cursor == size && used == 7, "parse length");
    check(ast[0].first == 1 && ast[1].next == 7 && !ast[7].next, "siblings");
    check(ast[1].first == 2 && ast[2].next == 3 && ast[3].first == 4, "nesting");
    check(ast[3].next == 5 && !ast[5].first && ast[5].next == 6, "empty list");
    check(ast[6].end - ast[6].start == 8 && source[ast[7].start] == 'x', "span");
}
