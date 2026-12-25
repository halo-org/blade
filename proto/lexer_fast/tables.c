#include "lex.h"
#include <stdlib.h>
#include <string.h>

Byte kind[256], hex_digit[256];
uint64_t keywords[256];

void init_lexer(void) {
    static const char keys[][9] = {
        "fn", "mod", "module", "let", "var", "type", "struct", "enum", "match",
        "if", "else", "for", "while", "in", "return", "assert", "proof", "spec",
        "requires", "ensures", "bounds", "effects", "using", "end", "true",
        "false", "const", "by", "do", "set", "run"
    };
    memset(keywords, 0, sizeof keywords);
    for (unsigned i = 0; i < sizeof keys / sizeof *keys; ++i) {
        uint64_t key = load8((const Byte *)keys[i]);
        unsigned slot = hash_word(key);
        if (keywords[slot]) abort();
        keywords[slot] = key;
    }
    memset(kind, ERROR, sizeof kind);
    kind[' '] = GAP;
    for (int c = 9; c <= 13; ++c) kind[c] = GAP;
    for (int c = 'a'; c <= 'z'; ++c) kind[c] = kind[c - 32] = IDENT;
    kind['_'] = IDENT;
    for (int c = '0'; c <= '9'; ++c) kind[c] = NUMBER;
    for (const char *p = "0123456789ABCDEFabcdef"; *p; ++p) hex_digit[(Byte)*p] = 1;
    // Punctuation is byte-granular. A parser may compose adjacent operators.
    for (const char *p = "@,:;()[]{}"; *p; ++p) kind[(Byte)*p] = DELIM;
    for (const char *p = ".+-*/%!=<>&|^~?"; *p; ++p) kind[(Byte)*p] = OP;
    kind['"'] = STRING;
}
