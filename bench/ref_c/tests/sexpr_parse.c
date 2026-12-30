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
    complete(ast, (used + 1) * sizeof *ast);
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
    if (!strcmp(name, "extra")) text = "(a(b)c)\"()\")";
    if (!strcmp(name, "hidden")) text = "()(\";\" ; )\n";
    if (!strcmp(name, "nested")) text = "(a(\"inside ( ; )";
    if (!strcmp(name, "slash")) text = "()\"line\\\n;still inside";
    if (!strcmp(name, "late")) text = "(ok); (\n(()) ; hidden\n)";
    if (!strcmp(name, "no-lf")) text = "(();\r)";
    if (!strcmp(name, "siblings")) text = "()atom\"text\"()\"";
    if (!strcmp(name, "parens")) text = "(\"(;)\"; ))\n()";
    if (!strcmp(name, "deep-quote")) text = "((((((((((((((((\"tail\\";
    if (!strcmp(name, "odd")) text = "()\"\\\\\\\"";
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

/* The atom abuts a string. Neither the punctuation inside that string
   nor the quote and closes in the comment may split the sibling chain. */
static void siblings(void) {
    const unsigned widths[] = {1, 7, 8, 15, 16, 17, 31, 32, 33, 63, 64, 65, 127, 128, 255, 511};
    const char tail[] = "\";()\"\t;\"))\nx";
    for (unsigned depth = 1; depth <= 16; ++depth) {
        unsigned n = widths[depth - 1];
        size_t start = size - (2 * depth + n + sizeof tail - 1);
        check(start >= size - 1024, "long atom exceeds suffix");
        memset(source + size - 1024, '\n', 1024);
        memset(source + start, '(', depth);
        memset(source + start + depth, 'a', n);
        memcpy(source + start + depth + n, tail, sizeof tail - 1);
        memset(source + size - depth, ')', depth);
        exercise(1024);
        unsigned first = depth + 1;
        check(used == depth + 3 && ast[depth].first == first, "sibling count");
        check(ast[first].end - ast[first].start == n && ast[first].next == first + 1,
              "long atom");
        check(ast[first + 1].start == ast[first].end && ast[first + 1].next == used,
              "adjacent string");
        check(ast[used].start == size - depth - 1 && !ast[used].next, "last child");
    }
}

/* All 256 byte values occur inside adjacent quoted siblings, including
   embedded NUL and high bytes. Only quote and backslash need escaping. */
static void binary_strings(void) {
    for (unsigned depth = 0; depth <= 16; ++depth) {
        size_t start = size - (2 * depth + 3 * 256 + 2), p = start;
        memset(source + size - 1024, '\n', 1024);
        memset(source + p, '(', depth);
        p += depth;
        for (unsigned i = 0; i < 256; ++i) {
            unsigned b = (i + depth) % 256;
            source[p++] = '"';
            if (b == '"' || b == '\\') source[p++] = '\\';
            ((unsigned char *)source)[p++] = (unsigned char)b;
            source[p++] = '"';
        }
        check(p + depth == size, "quoted suffix size");
        memset(source + p, ')', depth);
        exercise(1024);
        check(used == depth + 256 && ast[depth].first == depth + 1, "quoted children");
        for (unsigned i = 0; i < 256; ++i) {
            node n = ast[depth + i + 1];
            check(n.next == (i == 255 ? 0 : depth + i + 2), "quoted links");
            check((unsigned char)source[n.end - 2] == (i + depth) % 256, "quoted byte");
        }
    }
}

/* Reopen the list stack on each side of an empty sibling. The same
   depth slots must build two independent chains, not link their leaves. */
static void reopen(void) {
    for (unsigned depth = 1; depth <= 16; ++depth) {
        size_t start = size - 4 * depth - 4;
        memset(source + size - 1024, '\n', 1024);
        memset(source + start, '(', depth);
        source[start + depth] = 'a';
        memset(source + start + depth + 1, ')', depth);
        memcpy(source + start + 2 * depth + 1, "()", 2);
        memset(source + start + 2 * depth + 3, '(', depth);
        source[size - depth - 1] = 'b';
        memset(source + size - depth, ')', depth);
        exercise(1024);
        unsigned empty = depth + 2;
        check(used == 2 * depth + 3 && ast[1].next == empty, "left list");
        check(!ast[empty].first && ast[empty].next == empty + 1, "empty sibling");
        check(!ast[empty + 1].next && ast[empty + 1].end == size, "right list");
        check(!ast[depth + 1].next && !ast[used].next, "isolated leaves");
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
    /* Start and finish inside a single token with no padding to stop it. */
    memset(source, 'a', size);
    exercise(size);
    check(used == 1 && !ast[1].start && ast[1].end == size, "full-width atom");
    memset(source, '\\', size);
    source[0] = source[size - 1] = '"';
    exercise(size);
    check(used == 1 && !ast[1].start && ast[1].end == size, "full-width string");
    boundaries();
    siblings();
    binary_strings();
    reopen();
    /* An escaped quote keeps the first close inside a string. The next
       close is hidden in a comment until LF, not CR. A real atom must
       still attach to the innermost list and end just before its close. */
    const char resumed[] = "\"a\\\");\";ignored\r)\nlast";
    for (unsigned depth = 1; depth <= 16; ++depth) {
        size_t start = size - 2 * depth - (sizeof resumed - 1);
        memset(source + size - 1024, '\n', 1024);
        memset(source + start, '(', depth);
        memcpy(source + start + depth, resumed, sizeof resumed - 1);
        memset(source + size - depth, ')', depth);
        exercise(1024);
        check(used == depth + 2 && ast[depth].first == depth + 1, "resumed string");
        check(ast[depth + 1].next == used && ast[used].end == size - depth &&
              ast[used].start == size - depth - 4, "resumed atom");
    }
    /* At each close, attach a fresh atom one level higher. A comment
       hides a fake close and quote just before each new sibling. */
    const char sibling[] = ";)\"\r\nx)";
    for (unsigned depth = 1; depth <= 16; ++depth) {
        size_t start = size - depth * sizeof sibling;
        memset(source + size - 1024, '\n', 1024);
        memset(source + start, '(', depth);
        for (unsigned i = 0; i < depth; ++i)
            memcpy(source + start + depth + i * (sizeof sibling - 1), sibling, sizeof sibling - 1);
        exercise(1024);
        check(used == 2 * depth && ast[depth].first == depth + 1, "closing count");
        for (unsigned i = 0; i < depth; ++i) {
            unsigned atom = depth + 1 + i;
            check(ast[atom].end + 1 == ast[depth - i].end && !ast[atom].next, "closing extent");
            if (i) check(ast[depth - i + 1].next == atom, "closing sibling");
        }
    }
    /* Place an empty list before each nested list and a string after
       it. Check both sibling links as each child list returns. */
    for (unsigned depth = 1; depth <= 16; ++depth) {
        size_t start = size - 6 * depth + 2;
        memset(source + size - 1024, '\n', 1024);
        for (unsigned i = 0; i < depth; ++i) {
            if (i + 1 < depth) memcpy(source + start + 3 * i, "(()", 3);
            else source[start + 3 * i] = '(';
            memcpy(source + size - 3 * (i + 1), "\"\")", 3);
        }
        exercise(1024);
        check(used == 3 * depth - 1, "mixed children count");
        for (unsigned i = 0; i + 1 < depth; ++i) {
            unsigned empty = 2 * i + 2, last = used - i;
            check(!ast[empty].first && ast[empty].next == empty + 1, "empty before list");
            check(ast[empty + 1].next == last && !ast[last].next, "string after list");
            check(ast[last].end + 1 == ast[empty - 1].end, "string before close");
        }
    }
    /* Fill the whole suffix with exactly 512 lists. As the enclosing
       depth changes, old sibling slots become parent links and vice versa. */
    for (unsigned depth = 0; depth < 16; ++depth) {
        size_t start = size - 1024;
        memset(source + start, '(', depth);
        for (size_t p = start + depth; p < size - depth; p += 2) memcpy(source + p, "()", 2);
        memset(source + size - depth, ')', depth);
        exercise(1024);
        check(used == 512 && ast[depth].first == depth + 1, "dense list count");
        for (unsigned i = depth + 1; i <= used; ++i) {
            node n = ast[i];
            check(!n.first && n.next == (i == used ? 0 : i + 1), "dense siblings");
            check(n.start == start + depth + 2 * (i - depth - 1) && n.end == n.start + 2,
                  "empty list spans");
        }
    }
    /* After a full-depth descent, pop one level at a time and open
       a new list with an atom and a string. Reuse each freed slot. */
    for (unsigned depth = 1; depth <= 16; ++depth) {
        const char branch[] = ")(a\";\")";
        size_t start = size - depth * sizeof branch;
        memset(source + size - 1024, '\n', 1024);
        memset(source + start, '(', depth);
        for (unsigned i = 0; i < depth; ++i)
            memcpy(source + start + depth + i * (sizeof branch - 1), branch, sizeof branch - 1);
        exercise(1024);
        check(used == 4 * depth && ast[depth].first == 0, "empty leaf");
        for (unsigned i = 0; i < depth; ++i) {
            unsigned list = depth + 1 + 3 * i;
            check(ast[depth - i].next == list && !ast[list].next, "reopened list");
            check(ast[list].first == list + 1 && ast[list + 1].next == list + 2 &&
                  !ast[list + 2].next, "reopened children");
            check(ast[list + 2].end + 1 == ast[list].end, "reopened string extent");
        }
    }
    /* A comment after each atom hides delimiters that become ordinary
       data in the strings on the way back out. End at the last byte. */
    for (unsigned depth = 1; depth <= 16; ++depth) {
        const char open[] = "(key; ) ( \"\n", close[] = "\"(; )\")";
        size_t start = size - depth * (sizeof open + sizeof close - 2);
        memset(source + size - 1024, '\n', 1024);
        for (unsigned i = 0; i < depth; ++i) {
            memcpy(source + start + i * (sizeof open - 1), open, sizeof open - 1);
            memcpy(source + size - (i + 1) * (sizeof close - 1), close, sizeof close - 1);
        }
        exercise(1024);
        check(used == 3 * depth, "comment and string count");
        for (unsigned i = 0; i < depth; ++i) {
            unsigned list = 2 * i + 1, atom = list + 1, tail = used - i;
            check(ast[list].first == atom && ast[atom].next == atom + 1, "atom sibling");
            check(ast[atom].end == ast[atom].start + 3, "comment starts after key");
            check(ast[list].next == (i ? tail + 1 : 0), "enclosing sibling");
            check(!ast[tail].next && ast[tail].end + 1 == ast[list].end, "string closes list");
        }
    }
    /* With no spaces, each delimiter ends one token and begins the next.
       Semicolons and parentheses inside the string remain ordinary data. */
    for (unsigned n = 1; n <= 32; ++n) {
        const char group[] = "()id\"(;)\"";
        size_t start = size - 2 - n * (sizeof group - 1);
        memset(source + size - 1024, '\n', 1024);
        source[start] = '(';
        for (unsigned i = 0; i < n; ++i)
            memcpy(source + start + 1 + i * (sizeof group - 1), group, sizeof group - 1);
        source[size - 1] = ')';
        exercise(1024);
        check(used == 1 + 3 * n && ast[1].first == 2, "adjacent group count");
        for (unsigned i = 2; i <= used; i += 3) {
            node empty = ast[i], atom = ast[i + 1], text = ast[i + 2];
            check(!empty.first && empty.next == i + 1 && atom.next == i + 2, "adjacent links");
            check(empty.end == atom.start && atom.end == text.start, "adjacent spans");
            check(text.end == text.start + 5 && text.next == (i + 2 == used ? 0 : i + 3),
                  "adjacent string");
        }
    }
    /* Each inner close returns to a sibling atom. Hide an extra close in
       a comment after either an atom or a quoted list at the deepest level. */
    const char leaves[][9] = {"item ;)\n", "\"()\" ;)\n"};
    for (unsigned depth = 1; depth <= 16; ++depth) {
        for (unsigned kind = 0; kind < 2; ++kind) {
            size_t len = strlen(leaves[kind]);
            memset(source + size - 1024, '\n', 1024);
            size_t pos = size - (3 * depth - 1 + len);
            for (unsigned i = 0; i < depth; ++i) source[pos++] = '(';
            memcpy(source + pos, leaves[kind], len);
            pos += len;
            for (unsigned i = 1; i < depth; ++i) {
                source[pos++] = ')';
                source[pos++] = 'a';
            }
            source[pos++] = ')';
            check(pos == size, "unwind fixture extent");
            exercise(1024);
            check(used == 2 * depth && ast[1].end == size, "unwind nodes");
            for (unsigned i = 0; i + 1 < depth; ++i) {
                node list = ast[depth - i];
                unsigned sibling = depth + 2 + i;
                check(list.next == sibling && list.end == ast[sibling].start, "unwind link");
                check(!ast[sibling].next && ast[sibling].end == list.end + 1, "unwind atom");
            }
        }
    }
    /* Surround the central child with two siblings at every level.
       The left links advance during descent, the right links unwind
       in reverse order. Only the innermost atom needs spaces. */
    for (unsigned depth = 1; depth <= 16; ++depth) {
        memset(source + size - 1024, '\n', 1024);
        size_t start = size - 4 * depth - 3;
        for (unsigned i = 0; i < depth; ++i) {
            memcpy(source + start + 2 * i, "(a", 2);
            memcpy(source + size - 2 * (i + 1), "b)", 2);
        }
        memcpy(source + start + 2 * depth, " z ", 3);
        exercise(1024);
        check(used == 3 * depth + 1, "sandwiched nodes");
        for (unsigned i = 0; i < depth; ++i) {
            unsigned left = 2 * i + 2, right = used - i;
            check(ast[left - 1].first == left && ast[left].next == left + 1, "left link");
            check(ast[left + 1].next == right && !ast[right].next, "right link");
        }
    }
    /* Each close except the last frees a slot immediately reused
       for an empty sibling. The innermost string looks like a list. */
    for (unsigned depth = 1; depth <= 16; ++depth) {
        memset(source + size - 1024, '\n', 1024);
        size_t start = size - 4 * depth - 2;
        memset(source + start, '(', depth);
        memcpy(source + start + depth, "\"()\")", 5);
        for (unsigned i = 1; i < depth; ++i) memcpy(source + size - 3 * i, "())", 3);
        exercise(1024);
        check(used == 2 * depth && ast[depth].first == depth + 1, "quoted leaf");
        check(ast[depth + 1].end + 1 == ast[depth].end && !ast[depth + 1].next,
              "quoted extent");
        for (unsigned i = 1; i < depth; ++i) {
            unsigned right = used + 1 - i;
            check(ast[i].first == i + 1 && ast[i + 1].next == right, "reused slot");
            check(!ast[right].first && !ast[right].next && ast[right].end + 1 == ast[i].end,
                  "empty right sibling");
        }
    }
    /* Hide a close and a quote inside a comment after each nested
       list. The following string is a sibling, not part of the list. */
    const char quoted[] = ";)\"(\n\"(\")";
    for (unsigned depth = 1; depth <= 16; ++depth) {
        memset(source + size - 1024, '\n', 1024);
        size_t start = size - depth - 2 - (depth - 1) * (sizeof quoted - 1);
        memset(source + start, '(', depth);
        memcpy(source + start + depth, "v)", 2);
        for (unsigned i = 1; i < depth; ++i)
            memcpy(source + size - i * (sizeof quoted - 1), quoted, sizeof quoted - 1);
        exercise(1024);
        check(used == 2 * depth && ast[1].end == size, "commented siblings");
        for (unsigned i = 1; i < depth; ++i) {
            unsigned right = used + 1 - i;
            check(ast[i].first == i + 1 && ast[i + 1].next == right, "sibling after comment");
            check(ast[right].start == ast[i + 1].end + 5 && ast[right].end + 1 == ast[i].end,
                  "string after comment");
        }
    }
    /* Show a quoted opener before each descent and a quoted close
       on the way back. None of the strings need separating spaces. */
    for (unsigned depth = 1; depth <= 16; ++depth) {
        size_t start = size - 8 * depth - 2;
        memset(source + size - 1024, '\n', 1024);
        for (unsigned i = 0; i < depth; ++i) {
            memcpy(source + start + 4 * i, "(\"(\"", 4);
            memcpy(source + size - 4 * (i + 1), "\")\")", 4);
        }
        memcpy(source + start + 4 * depth, "\"\"", 2);
        exercise(1024);
        check(used == 3 * depth + 1 && ast[1].end == size, "quoted descent");
        for (unsigned i = 0; i < depth; ++i) {
            unsigned left = 2 * i + 2, right = used - i;
            check(ast[left - 1].first == left && ast[left].next == left + 1, "quoted opener");
            check(ast[left + 1].next == right && !ast[right].next, "quoted close");
            check(ast[left].end == ast[left + 1].start && ast[left + 1].end == ast[right].start,
                  "adjacent quoted spans");
        }
    }
    /* A semicolon ends the atom without a separator. Skip an unmatched
       quote and close in each comment, then resume at an empty list. */
    const char part[] = "x;\")\n()";
    for (unsigned n = 1; n <= 16; ++n) {
        size_t width = sizeof part - 1, start = size - n * width - 2;
        memset(source + size - 1024, '\n', 1024);
        source[start] = '(';
        for (unsigned i = 0; i < n; ++i) memcpy(source + start + 1 + i * width, part, width);
        source[size - 1] = ')';
        exercise(1024);
        check(used == 1 + 2 * n && ast[1].first == 2, "comment siblings");
        for (unsigned i = 0; i < n; ++i) {
            unsigned atom = 2 * i + 2;
            check(ast[atom].end == start + i * width + 2 && ast[atom].next == atom + 1,
                  "atom before comment");
            node list = ast[atom + 1];
            check(!list.first && list.end == start + (i + 1) * width + 1 &&
                  list.start + 2 == list.end && list.next == (i + 1 == n ? 0 : atom + 2),
                  "list after comment");
        }
    }
    /* With no separating space, an empty list gives way to a string
       containing a comment marker, an escaped quote and a close. */
    const char adjacent[] = "()\";\\\")\"";
    for (unsigned n = 1; n <= 16; ++n) {
        size_t width = sizeof adjacent - 1, start = size - n * width - 2;
        memset(source + size - 1024, '\n', 1024);
        source[start] = '(';
        for (unsigned i = 0; i < n; ++i)
            memcpy(source + start + 1 + i * width, adjacent, width);
        source[size - 1] = ')';
        exercise(1024);
        check(used == 1 + 2 * n && ast[1].first == 2, "quoted siblings");
        for (unsigned i = 0; i < n; ++i) {
            unsigned id = 2 * i + 2;
            node list = ast[id], string = ast[id + 1];
            check(!list.first && list.start == start + 1 + i * width &&
                  list.end == list.start + 2 && list.next == id + 1, "list before string");
            check(!string.first && string.start == list.end && string.end == list.start + width &&
                  string.next == (i + 1 == n ? 0 : id + 2), "escaped sibling");
        }
    }
    /* A newline ends the comment after a child list, but the next
       newline belongs to a quoted sibling. No space separates the
       end of that string and the beginning of the next list. */
    const char multiline[] = "(x);\"\r\n\"a\nb\"";
    for (unsigned n = 1; n <= 16; ++n) {
        size_t width = sizeof multiline - 1, start = size - n * width - 2;
        memset(source + size - 1024, '\n', 1024);
        source[start] = '(';
        for (unsigned i = 0; i < n; ++i)
            memcpy(source + start + 1 + i * width, multiline, width);
        source[size - 1] = ')';
        exercise(1024);
        check(used == 1 + 3 * n && ast[1].first == 2, "multiline siblings");
        for (unsigned i = 0; i < n; ++i) {
            unsigned id = 3 * i + 2;
            node list = ast[id], string = ast[id + 2];
            check(list.start == start + 1 + i * width && list.end == list.start + 3 &&
                  list.first == id + 1 && list.next == id + 2, "list before CRLF");
            check(string.start == list.end + 4 && string.end == list.start + width &&
                  string.next == (i + 1 == n ? 0 : id + 3), "multiline quote");
        }
    }
    /* Each enclosing list resumes after its child at a string that
       looks like a comment. Use an empty string at the center so the
       innermost list can occupy the last of the 16 reader slots. */
    const char resume[] = "\";\"b)";
    for (unsigned depth = 1; depth <= 16; ++depth) {
        size_t start = size - 2 - depth * (2 + sizeof resume - 1);
        memset(source + size - 1024, '\n', 1024);
        for (unsigned i = 0; i < depth; ++i) {
            memcpy(source + start + 2 * i, "(a", 2);
            memcpy(source + size - (i + 1) * (sizeof resume - 1), resume, sizeof resume - 1);
        }
        memcpy(source + start + 2 * depth, "\"\"", 2);
        exercise(1024);
        check(used == 4 * depth + 1 && !ast[2 * depth + 1].first, "empty center");
        for (unsigned i = 0; i < depth; ++i) {
            unsigned list = 2 * i + 1, atom = used - 2 * i;
            check(ast[list].first == list + 1 && ast[list + 1].next == list + 2,
                  "child after atom");
            check(ast[list + 2].next == atom - 1 && ast[atom - 1].next == atom &&
                  !ast[atom].next && ast[atom].end + 1 == ast[list].end, "resumed siblings");
        }
    }
    /* After each close, attach three adjacent siblings, including
       at top level. Quoted parentheses must not touch the stack. End
       with an empty list so removing its close invalidates the input. */
    const char siblings[] = ")\"(\"x\")\"";
    for (unsigned depth = 1; depth <= 16; ++depth) {
        size_t start = size - 3 - depth * sizeof siblings;
        memset(source + size - 1024, '\n', 1024);
        memset(source + start, '(', depth);
        source[start + depth] = 'z';
        for (unsigned i = 0; i < depth; ++i)
            memcpy(source + start + depth + 1 + i * (sizeof siblings - 1),
                   siblings, sizeof siblings - 1);
        memcpy(source + size - 2, "()", 2);
        exercise(1024);
        check(used == 4 * depth + 2 && !ast[depth + 1].next, "innermost atom");
        check(!ast[used].first && ast[used].end == size, "final empty list");
        for (unsigned list = 1; list <= depth; ++list) {
            unsigned id = depth + 2 + 3 * (depth - list);
            check(ast[list].first == list + 1 && ast[list].next == id, "list siblings");
            check(ast[id].next == id + 1 && ast[id + 1].next == id + 2 &&
                  ast[id + 2].next == (list == 1 ? used : 0) &&
                  ast[id + 2].end == ast[list].end + 7,
                  "quoted siblings");
        }
    }
    /* A comment hides a close and a quote at every depth. Before
       closing each list for real, attach a quoted list and a string
       containing a semicolon. Check where each nested list resumes. */
    const char open[] = "(a;)\"\n", close[] = "\"()\"\";\")";
    for (unsigned depth = 1; depth <= 16; ++depth) {
        size_t pos = size - depth * (sizeof open + sizeof close - 2);
        memset(source + size - 1024, '\n', 1024);
        for (unsigned j = 0; j < depth; ++j) {
            memcpy(source + pos, open, sizeof open - 1);
            pos += sizeof open - 1;
        }
        for (unsigned j = 0; j < depth; ++j) {
            memcpy(source + pos, close, sizeof close - 1);
            pos += sizeof close - 1;
        }
        exercise(1024);
        check(used == 4 * depth && ast[1].end == size, "commented lists");
        for (unsigned j = 0; j < depth; ++j) {
            unsigned list = 2 * j + 1, quoted = used - 2 * j - 1;
            check(ast[list].first == list + 1 && ast[list + 1].next == list + 2,
                  "head before comment");
            check(ast[list].next == (j ? quoted + 2 : 0), "resume after list");
            check(!ast[quoted].first && ast[quoted].next == quoted + 1 &&
                  !ast[quoted + 1].next && ast[quoted + 1].end + 1 == ast[list].end,
                  "quoted children");
        }
    }
    /* Alternate an empty list with a nonempty sibling at top level.
       The quoted semicolon stays in the first child. A real comment
       then hides two would-be closes before an empty final child. */
    const char top_pairs[] = "()(\";\";))\n())";
    for (unsigned n = 1; n <= 16; ++n) {
        size_t width = sizeof top_pairs - 1, start = size - n * width;
        memset(source + size - 1024, '\n', 1024);
        for (unsigned i = 0; i < n; ++i)
            memcpy(source + start + i * width, top_pairs, width);
        exercise(1024);
        check(used == 4 * n, "top-level pairs");
        for (unsigned i = 0; i < n; ++i) {
            unsigned id = 4 * i + 1;
            size_t pos = start + i * width;
            node empty = ast[id], list = ast[id + 1], last = ast[id + 3];
            check(empty.start == pos && empty.end == pos + 2 && !empty.first &&
                  empty.next == id + 1, "empty left sibling");
            check(list.start == empty.end && list.end == pos + width &&
                  list.first == id + 2 && list.next == (i + 1 < n ? id + 4 : 0),
                  "nonempty right sibling");
            check(ast[id + 2].next == id + 3 && last.end + 1 == list.end &&
                  !last.first && !last.next, "final empty child");
        }
    }
    /* End one atom with a comment hiding a quote and a close. In
       the nested list an escaped quote keeps the semicolon inside
       the string, which ends immediately before another atom. */
    const char tucked[] = "(a;\")\n(\"\\\";\"b)c)";
    for (unsigned n = 1; n <= 16; ++n) {
        size_t width = sizeof tucked - 1, start = size - n * width;
        memset(source + size - 1024, '\n', 1024);
        for (unsigned i = 0; i < n; ++i)
            memcpy(source + start + i * width, tucked, width);
        exercise(1024);
        check(used == 6 * n, "tucked atoms");
        for (unsigned i = 0; i < n; ++i) {
            unsigned id = 6 * i + 1;
            size_t pos = start + i * width;
            node *p = ast + id;
            check(p[0].start == pos && p[0].end == pos + width && p[0].first == id + 1 &&
                  p[0].next == (i + 1 < n ? id + 6 : 0), "outer list");
            check(p[1].end == pos + 2 && p[1].next == id + 2 && p[2].first == id + 3 &&
                  p[2].next == id + 5 && p[2].end == p[5].start, "outer siblings");
            check(p[3].end == p[3].start + 5 && p[3].next == id + 4 &&
                  p[4].start == p[3].end && !p[4].next && !p[5].next, "inner siblings");
        }
    }
    /* A quote in the comment cannot absorb the following list. The
       same semicolon inside a string cannot hide an empty sibling. */
    const char hinged[] = "((a);\"(\n(\";\"())b)";
    for (unsigned n = 1; n <= 16; ++n) {
        size_t width = sizeof hinged - 1, start = size - n * width;
        memset(source + size - 1024, ' ', 1024);
        for (unsigned i = 0; i < n; ++i)
            memcpy(source + start + i * width, hinged, width);
        exercise(1024);
        check(used == 7 * n, "hinged lists");
        for (unsigned i = 0; i < n; ++i) {
            unsigned id = 7 * i + 1;
            size_t pos = start + i * width;
            node *p = ast + id;
            check(p[0].start == pos && p[0].end == pos + width && p[0].first == id + 1 &&
                  p[0].next == (i + 1 < n ? id + 7 : 0), "list extent");
            check(p[1].first == id + 2 && p[1].next == id + 3 && !p[2].next &&
                  p[3].start == pos + 8 && p[3].first == id + 4, "comment gap");
            check(p[4].end == p[4].start + 3 && p[4].next == id + 5 &&
                  p[5].start == p[4].end && !p[5].first && !p[5].next, "quoted delimiter");
            check(p[3].next == id + 6 && p[3].end == p[6].start && !p[6].next &&
                  p[6].end + 1 == p[0].end, "atom after list");
        }
    }
    /* The unmatched quote and close in the comment must not hide
       the nested empty list. The string ends right before an atom. */
    const char quoted_atom[] = "(x;\")\n(())\";(\"y)";
    for (unsigned n = 1; n <= 16; ++n) {
        size_t width = sizeof quoted_atom - 1, start = size - n * width;
        memset(source + size - 1024, ' ', 1024);
        for (unsigned i = 0; i < n; ++i)
            memcpy(source + start + i * width, quoted_atom, width);
        exercise(1024);
        check(used == 6 * n, "adjacent forms");
        for (unsigned i = 0; i < n; ++i) {
            unsigned id = 6 * i + 1;
            size_t pos = start + i * width;
            node *p = ast + id;
            check(p[0].start == pos && p[0].end == pos + width && p[0].first == id + 1 &&
                  p[0].next == (i + 1 < n ? id + 6 : 0), "outer siblings");
            check(p[1].end == pos + 2 && p[1].next == id + 2 && p[2].start == pos + 6 &&
                  p[2].first == id + 3 && p[2].next == id + 4, "comment after atom");
            check(!p[3].first && !p[3].next && p[3].end == pos + 9, "nested empty list");
            check(p[4].start == p[2].end && p[4].end == pos + 14 && p[4].next == id + 5 &&
                  p[5].start == p[4].end && !p[5].next && p[5].end + 1 == p[0].end,
                  "adjacent string and atom");
        }
    }
    /* An escaped quote keeps the first semicolon inside the string.
       The second semicolon hides a close between the list and the
       next string. Neither string needs a space before a list. */
    const char hidden_close[] = "(\"a\\\";\"(u);)\n\"(\"())";
    for (unsigned n = 1; n <= 16; ++n) {
        size_t width = sizeof hidden_close - 1, start = size - n * width;
        memset(source + size - 1024, ' ', 1024);
        for (unsigned i = 0; i < n; ++i)
            memcpy(source + start + i * width, hidden_close, width);
        exercise(1024);
        check(used == 6 * n, "string and list count");
        for (unsigned i = 0; i < n; ++i) {
            unsigned id = 6 * i + 1;
            size_t pos = start + i * width;
            node *p = ast + id;
            check(p[0].start == pos && p[0].end == pos + width && p[0].first == id + 1 &&
                  p[0].next == (i + 1 < n ? id + 6 : 0), "forest links");
            check(p[1].start == pos + 1 && p[1].end == pos + 7 && p[1].next == id + 2 &&
                  p[2].start == p[1].end && p[2].first == id + 3 && p[2].next == id + 4,
                  "list after escaped quote");
            check(p[3].end == pos + 9 && !p[3].next && p[2].end == pos + 10 &&
                  p[4].start == pos + 13 && p[4].end == pos + 16 && p[4].next == id + 5,
                  "comment between siblings");
            check(p[5].start == p[4].end && !p[5].first && !p[5].next &&
                  p[5].end + 1 == p[0].end, "final empty list");
        }
    }
    /* A carriage return does not end a comment. Skip the close
       before the newline, then read a quoted semicolon and a list
       without intervening whitespace. */
    const char hidden_cr[] = "(a();\r)\n\";\"(\"x\"))";
    for (unsigned n = 1; n <= 16; ++n) {
        size_t width = sizeof hidden_cr - 1, start = size - n * width;
        memset(source + size - 1024, ' ', 1024);
        for (unsigned i = 0; i < n; ++i)
            memcpy(source + start + i * width, hidden_cr, width);
        exercise(1024);
        check(used == 6 * n, "comment forest size");
        for (unsigned i = 0; i < n; ++i) {
            unsigned id = 6 * i + 1;
            size_t pos = start + i * width;
            node *p = ast + id;
            check(p[0].start == pos && p[0].end == pos + width && p[0].first == id + 1 &&
                  p[0].next == (i + 1 < n ? id + 6 : 0), "outer list links");
            check(p[1].end == pos + 2 && p[1].next == id + 2 && !p[2].first &&
                  p[2].end == pos + 4 && p[2].next == id + 3, "empty list after atom");
            check(p[3].start == pos + 8 && p[3].end == pos + 11 && p[3].next == id + 4 &&
                  p[4].start == p[3].end && p[4].first == id + 5 && !p[4].next &&
                  p[5].end + 1 == p[4].end && !p[5].next, "siblings after comment");
        }
    }
    /* Parentheses in a quoted item and a comment do not change
       nesting. Check both empty siblings around the second string. */
    const char quoted_siblings[] = "(a(\"()\")();)\n\";\"())";
    for (unsigned n = 1; n <= 16; ++n) {
        size_t width = sizeof quoted_siblings - 1, start = size - n * width;
        memset(source + size - 1024, ' ', 1024);
        for (unsigned i = 0; i < n; ++i)
            memcpy(source + start + i * width, quoted_siblings, width);
        exercise(1024);
        check(used == 7 * n, "nested sibling count");
        for (unsigned i = 0; i < n; ++i) {
            unsigned id = i * 7 + 1;
            size_t pos = start + i * width;
            node *p = ast + id;
            check(p[0].start == pos && p[0].end == pos + width && p[0].first == id + 1 &&
                  p[0].next == (i + 1 < n ? id + 7 : 0), "sibling forest links");
            check(p[1].next == id + 2 && p[2].first == id + 3 && p[2].next == id + 4 &&
                  p[3].start == pos + 3 && p[3].end == pos + 7 && !p[3].next,
                  "quoted list delimiters");
            check(!p[4].first && p[4].next == id + 5 && p[5].start == pos + 13 &&
                  p[5].end == p[6].start && p[5].next == id + 6 && !p[6].first &&
                  !p[6].next && p[6].end + 1 == p[0].end, "empty siblings after quote");
        }
    }
    /* A comment hides an opening delimiter between two nonempty
       lists. Check that the last empty sibling belongs to the parent. */
    const char hidden_open[] = "((a);(\n(\"x\" b)())";
    for (unsigned n = 1; n <= 16; ++n) {
        size_t width = sizeof hidden_open - 1, start = size - n * width;
        memset(source + size - 1024, ' ', 1024);
        for (unsigned i = 0; i < n; ++i)
            memcpy(source + start + i * width, hidden_open, width);
        exercise(1024);
        check(used == 7 * n, "comment-separated siblings");
        for (unsigned i = 0; i < n; ++i) {
            unsigned id = i * 7 + 1;
            size_t pos = start + i * width;
            node *p = ast + id;
            check(p[0].start == pos && p[0].end == pos + width && p[0].first == id + 1 &&
                  p[0].next == (i + 1 < n ? id + 7 : 0), "forest after comment");
            check(p[1].first == id + 2 && p[1].next == id + 3 && !p[2].next &&
                  p[3].start == pos + 7 && p[3].first == id + 4 && p[3].next == id + 6,
                  "list after hidden opening delimiter");
            check(p[4].start == pos + 8 && p[4].end == pos + 11 && p[4].next == id + 5 &&
                  !p[5].next && p[6].start == p[3].end && !p[6].next && !p[6].first,
                  "quoted and empty sibling spans");
        }
    }
    /* A quoted semicolon stays inside its string. The next semicolon
       hides a close, leaving the nested list in the same parent. */
    const char two_semicolons[] = "(\"(;)\"();)\n(a()b))";
    for (unsigned n = 1; n <= 16; ++n) {
        size_t width = sizeof two_semicolons - 1, start = size - n * width;
        memset(source + size - 1024, ' ', 1024);
        for (unsigned i = 0; i < n; ++i)
            memcpy(source + start + i * width, two_semicolons, width);
        exercise(1024);
        check(used == 7 * n, "quoted semicolon forest");
        for (unsigned i = 0; i < n; ++i) {
            unsigned id = i * 7 + 1;
            size_t pos = start + i * width;
            node *p = ast + id;
            check(p[0].start == pos && p[0].end == pos + width && p[0].first == id + 1 &&
                  p[0].next == (i + 1 < n ? id + 7 : 0), "parent after hidden close");
            check(p[1].end == pos + 6 && p[1].next == id + 2 && !p[2].first &&
                  p[2].next == id + 3 && p[3].start == pos + 11 && p[3].first == id + 4 &&
                  !p[3].next, "empty sibling before comment");
            check(p[4].next == id + 5 && !p[5].first && p[5].next == id + 6 &&
                  p[4].end == p[5].start && p[5].end == p[6].start && !p[6].next,
                  "empty list between atoms");
        }
    }
    /* A comment hides a close after each quoted semicolon. Put
       an atom just after every inner close, up to the depth limit. */
    const char layer[] = "(a\";\";)\n";
    for (unsigned n = 1; n <= 16; ++n) {
        size_t width = sizeof layer - 1, start = size - n * (width + 2);
        memset(source + size - 1024, ' ', 1024);
        for (unsigned i = 0; i < n; ++i) {
            memcpy(source + start + i * width, layer, width);
            memcpy(source + size - 2 * (i + 1), "b)", 2);
        }
        exercise(1024);
        check(used == 4 * n && !ast[1].next, "nested list size");
        for (unsigned i = 0; i < n; ++i) {
            unsigned id = 3 * i + 1, tail = used - i;
            node *p = ast + id;
            check(p->start == start + i * width && p->first == id + 1 &&
                  p->end == size - 2 * i && p->next == (i ? tail + 1 : 0), "delayed close");
            check(p[1].next == id + 2 && p[1].end == p[2].start && p[2].next == id + 3 &&
                  ast[tail].end == p->end - 1 && !ast[tail].next, "last atom");
        }
    }
    /* Each string hides a close after an escaped quote. Unwind the
       stack with empty strings next to bare atoms, without spaces. */
    const char opening[] = "(;(\n\"\\\")\"";
    for (unsigned n = 1; n <= 16; ++n) {
        size_t width = sizeof opening - 1, start = size - n * (width + 4);
        memset(source + size - 1024, ' ', 1024);
        for (unsigned i = 0; i < n; ++i) {
            memcpy(source + start + i * width, opening, width);
            memcpy(source + size - 4 * (i + 1), "\"\"x)", 4);
        }
        exercise(1024);
        check(used == 4 * n, "unwind size");
        for (unsigned i = 0; i < n; ++i) {
            unsigned id = 2 * i + 1, last = used - 2 * i;
            node *p = ast + id;
            check(p->start == start + i * width && p->end == size - 4 * i &&
                  p->first == id + 1 && p->next == (i ? last + 1 : 0), "unwind links");
            check(p[1].next == id + 2 && ast[last - 1].next == last && !ast[last].next &&
                  ast[last - 1].end == ast[last].start && ast[last].end == p->end - 1,
                  "unwind siblings");
        }
    }
    /* Open every list before the first atom. At each close, hide an
       opener in a string and a closer in a CRLF-terminated comment. */
    const char closing[] = "\";(\";)\r\nz)";
    for (unsigned n = 1; n <= 16; ++n) {
        size_t width = sizeof closing - 1, start = size - n * (1 + width);
        memset(source + size - 1024, ' ', 1024);
        memset(source + start, '(', n);
        for (unsigned i = 1; i <= n; ++i) memcpy(source + size - i * width, closing, width);
        exercise(1024);
        check(used == 3 * n, "closing size");
        for (unsigned i = 0; i < n; ++i) {
            unsigned last = used - 2 * i;
            node *p = ast + i + 1;
            check(p->start == start + i && p->end == size - i * width &&
                  p->first == i + 2 && p->next == (i ? last + 1 : 0), "closing links");
            check(ast[last - 1].start == p->end - width && ast[last - 1].next == last &&
                  ast[last].end == p->end - 1 && !ast[last].next, "closing siblings");
        }
    }
    /* Link each nested list to its trailing sibling, not to the
       sibling's atom. End with atoms at the bottom so all sixteen
       stack slots can hold parents without needing a seventeenth. */
    for (unsigned n = 1; n <= 16; ++n) {
        size_t start = size - 8 * n;
        memset(source + size - 1024, ' ', 1024);
        for (unsigned i = 0; i < n; ++i) {
            memcpy(source + start + 3 * i, "(a ", 3);
            memcpy(source + size - 5 * (i + 1), i + 1 == n ? " b c)" : " (b))", 5);
        }
        exercise(1024);
        check(used == 4 * n, "nested sibling count");
        for (unsigned i = 0; i < n; ++i) {
            unsigned id = 2 * i + 1, last = used - 2 * i;
            node *p = ast + id;
            check(p->start == start + 3 * i && p->end == size - 5 * i &&
                  p->first == id + 1 && p->next == (i ? last + 1 : 0), "parent links");
            check(p[1].next == id + 2 && !ast[last].next, "sibling links");
            if (i + 1 == n)
                check(ast[last - 1].next == last && ast[last].end == p->end - 1, "leaf links");
            else
                check(ast[last - 1].first == last && !ast[last - 1].next &&
                      ast[last].end == p->end - 2, "child links");
        }
    }
    /* Each parent starts with a quoted semicolon and a comment
       containing a close. Link the nested list to a string containing
       another close, leaving the real final close at the last byte. */
    for (unsigned n = 1; n <= 16; ++n) {
        size_t start = size - 15 * n;
        memset(source + size - 1024, ' ', 1024);
        for (unsigned i = 0; i < n; ++i) {
            memcpy(source + start + 8 * i, "(\"(;\";)\n", 8);
            memcpy(source + size - 7 * (i + 1), "\"x)\" z)", 7);
        }
        exercise(1024);
        check(used == 4 * n, "quoted sibling count");
        for (unsigned i = 0; i < n; ++i) {
            unsigned id = 2 * i + 1, last = used - 2 * i;
            node *p = ast + id;
            check(p->start == start + 8 * i && p->end == size - 7 * i &&
                  p->first == id + 1 && p->next == (i ? last + 1 : 0), "quoted list");
            check(p[1].start == p->start + 1 && p[1].end == p->start + 5 &&
                  p[1].next == id + 2, "quoted head");
            check(ast[last - 1].start == p->end - 7 && ast[last - 1].end == p->end - 3 &&
                  ast[last - 1].next == last && !ast[last].next, "quoted tail");
        }
    }
    /* Empty lists on both sides of a nested child have no first
       link but must still point to the next atom or quoted string. Reserve
       one of the sixteen open slots for the empty list. End the first
       atom at whitespace or at the next opening parenthesis. */
    for (unsigned trial = 0; trial < 16; ++trial) {
        unsigned n = 8 + trial / 2;
        size_t start = size - 12 * n;
        memset(source + size - 1024, ' ', 1024);
        for (unsigned i = 0; i < n; ++i) {
            memcpy(source + start + 5 * i, trial % 2 ? "(()vw" : "(()v ", 5);
            memcpy(source + size - 7 * (i + 1), "()\";)\")", 7);
        }
        exercise(1024);
        check(used == 5 * n, "empty list sibling count");
        for (unsigned i = 0; i < n; ++i) {
            unsigned id = 3 * i + 1, last = used - 2 * i;
            node *p = ast + id;
            check(p->start == start + 5 * i && p->end == size - 7 * i &&
                  p->first == id + 1 && p->next == (i ? last + 1 : 0), "paired list");
            check(!p[1].first && p[1].next == id + 2 && p[2].next == id + 3 &&
                  p[2].end == p->start + 4 + trial % 2,
                  "empty head link");
            check(!ast[last - 1].first && ast[last - 1].next == last &&
                  !ast[last].next && ast[last].end == p->end - 1, "empty tail link");
        }
    }
    /* Stop an atom on whitespace or a comment that hides a close.
       On the return path the same punctuation belongs to a string,
       immediately followed by a new atom with no intervening space. */
    for (unsigned trial = 0; trial < 16; ++trial) {
        unsigned n = 9 + trial / 2;
        size_t start = size - 12 * n;
        memset(source + size - 1024, ' ', 1024);
        for (unsigned i = 0; i < n; ++i) {
            memcpy(source + start + 6 * i, trial % 2 ? "(mm;)\n" : "(m ;)\n", 6);
            memcpy(source + size - 6 * (i + 1), "\";)\"z)", 6);
        }
        exercise(1024);
        check(used == 4 * n, "quoted sibling count");
        for (unsigned i = 0; i < n; ++i) {
            unsigned id = 2 * i + 1, last = used - 2 * i;
            node *p = ast + id;
            check(p->start == start + 6 * i && p->end == size - 6 * i &&
                  p->first == id + 1 && p->next == (i ? last + 1 : 0), "comment list");
            check(p[1].end == p->start + 2 + trial % 2 && p[1].next == id + 2,
                  "comment head span");
            check(ast[last - 1].start == p->end - 6 && ast[last - 1].next == last &&
                  ast[last].start == p->end - 2 && !ast[last].next, "quoted tail span");
        }
    }
    finish_cases();
}
