#define S1_DEFINE_TABLES
#include "parse.h"

static const uint8_t delimiters[256] = {
    [' ']=1, ['\t']=1, ['\r']=1, ['\n']=1, ['(']=2, [')']=2
};

unsigned checked_atom(const uint8_t *s, unsigned len, bool form) {
    if (form) {
        uint64_t bits = 0;
        memcpy(&bits, s, len < 8 ? len : 8);
        unsigned token = keyword(s, len, bits);
        if (token != HEAD) return token;
    } else if (digit(s[0])) {
        if (s[0] == '0' && len != 1) {
            if (len < 3 || s[1] != 'x') return INVALID;
            for (unsigned i = 2; i < len; i++)
                if (!digit(s[i]) && (s[i]|32u)-'a' >= 6) return INVALID;
        } else {
            for (unsigned i = 1; i < len; i++) if (!digit(s[i])) return INVALID;
        }
        return INTEGER;
    }
    if (!letter(*s)) return INVALID;
    for (unsigned i = 1; i < len; i++) {
        if (s[i] == '-' || s[i] == '.') {
            if (++i == len) return INVALID;
        }
        if (!letter(s[i]) && !digit(s[i])) return INVALID;
    }
    return form ? HEAD : name_tag(s, len);
}

/* Scalar reference and fallback for quotes, uncommon spacing and long
 * tokens. Never split a token at limit, never read beyond the input. */
bool scan(Parser *p, unsigned limit) {
    const uint8_t *s = p->s;
    unsigned i = p->i, n = p->n;
    while (i < limit) {
        unsigned ch = s[i];
        if (delimiters[ch] == 1) { i++; continue; }
        p->i = i;
        if (ch == ')') {
            if (!close_form(p, i++)) return false;
            continue;
        }
        bool form = ch == '(';
        if (form) {
            do i++; while (i < n && delimiters[s[i]] == 1);
        }
        unsigned first = i, token;
        if (ch == '"') {
            i++;
            while (i < n && s[i] != '"') {
                uint8_t c = s[i++];
                if (c < 32 || c > 126) return false;
                if (c == '\\') {
                    if (i == n || (s[i] != 'n' && s[i] != '"' && s[i] != '\\')) return false;
                    i++;
                }
            }
            if (i == n || (++i < n && !delimiters[s[i]])) return false;
            token = BYTES;
        } else {
            while (i < n && !delimiters[s[i]]) i++;
            if (i == first) return false;
            token = checked_atom(s + first, i - first, form);
        }
        if (!emit(p, p->i, i, token, form)) return false;
    }
    p->i = i;
    return true;
}

bool scalar(Arena *a, const uint8_t *s, size_t n) {
    Parser p;
    if (!start(&p, a, s, n)) return false;
    return finish(&p, scan(&p, n));
}
