#include "settings.h"
#include <errno.h>

size_t option_index(const struct options *table, const char *section, const char *key) {
    for (size_t i = 0; i < table->count; ++i) {
        const struct option_row *r = &table->rows[i];
        if (!strcmp(r->section, section) && !strcmp(r->key, key)) return i;
    }
    return 64;
}

static int name(const char *s) {
    return *s && !s[strspn(s, "abcdefghijklmnopqrstuvwxyz0123456789_-")];
}

static int option_value(struct option_row *r, char *s) {
    r->bits = 0;
    r->text = "";
    if (!strcmp(s, "true") || !strcmp(s, "false")) {
        r->kind = 2;
        r->bits = *s == 't';
        return 1;
    }
    if (*s == '"') {
        char *end = strchr(s+1, '"');
        if (!end || end[1]) return 0;
        *end = 0;
        r->kind = 3;
        r->text = s+1;
        return !strchr(r->text, 92);
    }
    r->kind = *s == '-';
    const char *digits = s + r->kind;
    if (!*digits || strlen(s) > 20 || digits[strspn(digits, "0123456789")]) return 0;
    errno = 0;
    if (r->kind) r->bits = (uint64_t)strtoll(s, NULL, 10);
    else r->bits = strtoull(s, NULL, 10);
    return !errno;
}

/* LF-separated ASCII assignments with unescaped strings. Keep each row's
   text in the input copy and account for string storage separately. */
static unsigned parse(struct options *t, size_t slots, size_t bytes) {
    char *section = "";
    for (char *line = t->source, *next; line; line = next) {
        next = strchr(line, 10);
        if (next) *next++ = 0;
        if (!*line || *line == '#') continue;
        if (*line == '[') {
            size_t end = strlen(line)-1;
            if (line[end] != ']') return 1;
            line[end] = 0;
            section = line+1;
            if (!name(section)) return 1;
            continue;
        }
        char *value = strchr(line, '=');
        if (!value) return 1;
        *value++ = 0;
        struct option_row row = {.section=section, .key=line};
        if (!name(line)) return 1;
        if (option_index(t, section, line) != 64) return 2;
        if (t->count == slots) return 3;
        if (!option_value(&row, value)) return 1;
        t->used += strlen(row.text);
        if (t->used > bytes) return 4;
        t->rows[t->count++] = row;
    }
    return 0;
}

unsigned read_options(struct options *t, const char *input, size_t n,
                      size_t slots, size_t bytes) {
    t->count = t->used = 0;
    if (n >= sizeof t->source || slots > 8) return 1;
    memcpy(t->source, input, n);
    t->source[n] = 0;
    unsigned status = parse(t, slots, bytes);
    if (status) t->count = t->used = 0;
    return status;
}
