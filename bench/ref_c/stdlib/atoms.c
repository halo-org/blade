#include "atoms.h"

static int blank(char c) {
    return c == ' ' || c == 10 || c == 9 || c == 13;
}

static int boundary(char c) {
    return blank(c) || c == '(' || c == ')' || c == ';';
}

/* Parse one event from a complete ASCII prefix. A comment at EOF is valid. */
enum node_kind read_node(const char *s, size_t n, size_t limit,
                         size_t *pos, size_t *depth, struct node_span *span) {
    while (*pos < n) {
        if (s[*pos] == ';') {
            while (*pos < n && s[*pos] != 10) ++*pos;
        } else if (blank(s[*pos])) ++*pos;
        else break;
    }
    if (*pos == n) return *depth ? node_list : node_end;
    size_t begin = *pos, level = *depth;
    enum node_kind kind = node_word;
    switch (s[begin]) {
    case '(':
        if (level == limit) return node_limit;
        ++*depth;
        ++*pos;
        kind = node_open;
        break;
    case ')':
        if (!level) return node_extra;
        level = --*depth;
        ++*pos;
        kind = node_close;
        break;
    case '"':
        ++*pos;
        while (*pos < n && s[*pos] != '"') {
            if (s[*pos] == 92) {
                ++*pos;
                if (*pos == n || !strchr("nrt\\\"", s[*pos])) return node_escape;
            } else if (s[*pos] < 32 || s[*pos] > 126) return node_byte;
            ++*pos;
        }
        if (*pos == n) return node_quote;
        ++*pos;
        if (*pos != n && !boundary(s[*pos])) return node_gap;
        kind = node_string;
        break;
    default:
        while (*pos < n && !boundary(s[*pos])) {
            if (s[*pos] == '"') return node_gap;
            if (s[*pos] < 32 || s[*pos] > 126) return node_byte;
            ++*pos;
        }
    }
    *span = (struct node_span){begin, *pos, level};
    return kind;
}
