#ifndef LEX_H
#define LEX_H

#include <stddef.h>
#include <stdint.h>

typedef uint8_t Byte;
typedef enum { ERROR, GAP, DELIM, OP, STRING, IDENT, KEYWORD, NUMBER, HEX } Kind;
// Offsets and lengths count source bytes. No input padding or sentinel is
// required. The caller supplies n token slots and n <= MAX_SOURCE bytes.
typedef struct {
    uint32_t start_offset;
    unsigned len : 28;
    unsigned kind : 4;
} Token;
#define MAX_SOURCE ((1u << 28) - 1)
_Static_assert(sizeof(Token) == 8, "compact token");

typedef uint32_t (*Lexer)(const Byte *src, uint32_t n, Token *out);
uint32_t scalar(const Byte *src, uint32_t n, Token *out);
uint32_t swar(const Byte *src, uint32_t n, Token *out);
uint32_t simd(const Byte *src, uint32_t n, Token *out);
void init_lexer(void);

extern Byte kind[256], hex_digit[256];
extern uint64_t keywords[256];

// Defined for unaligned input and either byte order.
static inline uint64_t load8(const Byte *p) {
    return (uint64_t)p[0]       | (uint64_t)p[1] << 8  | (uint64_t)p[2] << 16 |
           (uint64_t)p[3] << 24 | (uint64_t)p[4] << 32 | (uint64_t)p[5] << 40 |
           (uint64_t)p[6] << 48 | (uint64_t)p[7] << 56;
}

static inline unsigned hash_word(uint64_t key) {
    return (unsigned)((key * UINT64_C(0xd73c43fad1272a25)) >> 56);
}

// Maximal ASCII word runs. A digit-leading word must be decimal or 0x hex;
// e.g. 0x and 123abc are each one malformed literal, not an identifier.
static inline Kind classify(const Byte *p, uint32_t available, uint32_t len) {
    Kind k = kind[*p];
    if (k == IDENT && len >= 2 && len <= 8) {
        uint64_t key = 0;
        if (available >= 8) key = load8(p) & (UINT64_MAX >> ((8 - len) * 8));
        else for (unsigned i = 0; i < len; ++i) key |= (uint64_t)p[i] << (i * 8);
        return keywords[hash_word(key)] == key ? KEYWORD : IDENT;
    }
    if (*p == '0' && len > 1 && (p[1] | 32) == 'x') {
        if (len == 2) return ERROR;
        for (unsigned i = 2; i < len; ++i) if (!hex_digit[p[i]]) return ERROR;
        return HEX;
    }
    if (k == NUMBER) {
        for (unsigned i = 1; i < len; ++i) if ((unsigned)(p[i] - '0') > 9) return ERROR;
    }
    return k;
}

static inline int word(Byte c) { return kind[c] >= IDENT; }

// Quoted strings are byte preserving. A backslash escapes exactly one byte.
static inline uint32_t quoted(const Byte *s, uint32_t n, uint32_t i, Kind *k) {
    while (i < n) {
        Byte c = s[i++];
        if (c == '"') return i;
        if (c == '\\' && i < n) ++i;
    }
    *k = ERROR;
    return i;
}

#endif
