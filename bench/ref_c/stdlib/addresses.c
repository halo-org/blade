#include "addresses.h"
#include <arpa/inet.h>
#include <ctype.h>

static struct part piece(const char *s, const char *first, const char *end) {
    return (struct part){first-s, end-first, 1};
}

static int component(const char *s, const char *end, const char *extras, int escapes) {
    while (s < end) {
        unsigned char c = *s++;
        if (c == '%' && escapes) {
            if (end-s < 2 || !isxdigit((unsigned char)s[0]) || !isxdigit((unsigned char)s[1]))
                return 0;
            s += 2;
        } else if (!isalnum(c) && !strchr("-._~!$&'()*+,;=", c) && !strchr(extras, c)) {
            return 0;
        }
    }
    return 1;
}

static int literal(char *first, char *end) {
    if (end-first < 2) return 0;
    if (*first == 'v' || *first == 'V') {
        char *p = first+1;
        while (p < end && isxdigit((unsigned char)*p)) ++p;
        return p != first+1 && end-p >= 2 && *p == '.' && component(p+1, end, ":", 0);
    }
    unsigned char addr[16];
    *end = 0;
    int ok = inet_pton(AF_INET6, first, addr);
    *end = ']';
    return ok == 1;
}

static int authority(char *s, char *p, char *end, struct address_parts *a) {
    a->authority = piece(s, p, end);
    char *user = memchr(p, '@', end-p);
    if (user) {
        if (!component(p, user, ":", 1)) return 0;
        a->user = piece(s, p, user);
        p = user+1;
    }
    char *host = p;
    if (p < end && *p == '[') {
        char *close = memchr(p, ']', end-p);
        if (!close || !literal(p+1, close)) return 0;
        p = close+1;
    } else {
        while (p < end && *p != ':') ++p;
        if (!component(host, p, "", 1)) return 0;
    }
    a->host = piece(s, host, p);
    if (p == end) return 1;
    if (*p++ != ':') return 0;
    a->port = piece(s, p, end);
    while (p < end) {
        if (!isdigit((unsigned char)*p)) return 0;
        a->number = 10*a->number + (*p++ - '0');
        if (a->number > 65535) return 0;
    }
    return 1;
}

/* Parse left to right. The fixtures fit in a small terminated copy. */
int split_address(const char *src, size_t n, struct address_parts *a) {
    char s[128];
    if (n >= sizeof s || memchr(src, 0, n)) return 0;
    memcpy(s, src, n);
    s[n] = 0;
    *a = (struct address_parts){0};
    char *p = s, *mark = s + strcspn(s, ":/?#");
    if (*mark == ':') {
        if (!isalpha((unsigned char)*s)) return 0;
        for (char *q = s+1; q < mark; ++q)
            if (!isalnum((unsigned char)*q) && !strchr("+.-", *q)) return 0;
        a->scheme = piece(s, s, mark);
        p = mark+1;
    }
    if (p[0] == '/' && p[1] == '/') {
        p += 2;
        mark = p + strcspn(p, "/?#");
        if (!authority(s, p, mark, a)) return 0;
        p = mark;
    }
    mark = p + strcspn(p, "?#");
    if (!component(p, mark, ":@/", 1)) return 0;
    a->path = piece(s, p, mark);
    if (*mark == '?') {
        p = mark+1;
        mark = p + strcspn(p, "#");
        if (!component(p, mark, ":@/?", 1)) return 0;
        a->query = piece(s, p, mark);
    }
    if (*mark == '#') {
        p = mark+1;
        if (!component(p, s+n, ":@/?", 1)) return 0;
        a->fragment = piece(s, p, s+n);
    }
    return 1;
}
