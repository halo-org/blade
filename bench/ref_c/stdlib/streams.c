#include "streams.h"
#include <errno.h>

/* The fixture uses printable atoms and quoted strings without comments. */
size_t sexpr_events(const uint8_t *src, size_t n, uint64_t *hash) {
    size_t pos = 0, events = 0, depth = 0;
    while (pos < n) {
        uint8_t c = src[pos++];
        unsigned kind;
        if (c == ' ' || c == '\n' || c == '\t') continue;
        if (c == '(') {
            if (++depth > 16) return 0;
            kind = 1;
        } else if (c == ')') {
            if (!depth) return 0;
            --depth;
            kind = 2;
        } else if (c == '"') {
            while (pos < n && src[pos] != '"') {
                if (src[pos] < 32 || src[pos] == '\\') return 0;
                ++pos;
            }
            if (pos == n) return 0;
            ++pos;
            kind = 4;
        } else {
            if (c < 33 || c > 126) return 0;
            while (pos < n && src[pos] > 32 && src[pos] != '(' && src[pos] != ')') {
                if (src[pos] > 126 || src[pos] == '"') return 0;
                ++pos;
            }
            kind = 3;
        }
        *hash = fold(*hash, pos + 256*kind);
        ++events;
    }
    return depth ? 0 : events;
}

int commit_input(struct reader *r, size_t n) {
    if (n > r->capacity - r->end) return 0;
    r->end += n;
    return 1;
}

size_t read_line(struct reader *r, const uint8_t *src, uint8_t *out, size_t cap) {
    const uint8_t *first = src + r->start;
    const uint8_t *lf = memchr(first, '\n', r->end - r->start);
    if (!lf) return 0;
    size_t n = (size_t)(lf - first) + 1;
    if (n > cap) return 0;
    memcpy(out, first, n);
    r->start += n;
    if (r->start == r->end) r->start = r->end = 0;
    return n;
}

struct field {
    const char *section, *key, *text;
    long long number;
};

static size_t lookup_field(const struct field *fields, size_t n, const char *section,
                           const char *key) {
    for (size_t i = 0; i < n; ++i)
        if (!strcmp(section, fields[i].section) && !strcmp(key, fields[i].key)) return i;
    return n;
}

static int name_ok(const char *name) {
    const char *letters = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-";
    return *name && !name[strspn(name, letters)];
}

/* Parse the benchmark's sections, booleans, decimals and unescaped quoted
   values. Serialize in insertion order with no final LF. */
size_t config_roundtrip(const char *text, char *out, size_t cap, size_t *endpoint) {
    char pool[512];
    struct field entries[16];
    size_t count = 0, len = strlen(text);
    if (len >= sizeof pool || scalar_count((const uint8_t *)text, len) == SIZE_MAX) return 0;
    memcpy(pool, text, len + 1);
    const char *section = "";
    for (char *line = pool, *next; line; line = next) {
        next = strchr(line, '\n');
        if (next) *next++ = 0;
        if (!*line || *line == '#') continue;
        if (*line == '[') {
            char *close = strchr(line, ']');
            if (!close || close[1]) return 0;
            *close = 0;
            section = line + 1;
            if (!name_ok(section)) return 0;
            continue;
        }
        char *value = strchr(line, '=');
        if (!value || count == 16) return 0;
        char *end = value;
        while (end > line && end[-1] == ' ') --end;
        *end = 0;
        ++value;
        while (*value == ' ') ++value;
        if (!name_ok(line) || lookup_field(entries, count, section, line) != count) return 0;
        struct field *e = &entries[count++];
        *e = (struct field){section, line, value, 0};
        if (*value == '"') {
            char *close = strchr(value + 1, '"');
            if (!close || close[1] || strchr(value, '\\')) return 0;
        } else if (strcmp(value, "true") && strcmp(value, "false")) {
            errno = 0;
            e->number = strtoll(value, &end, 10);
            if (errno || value == end || *end) return 0;
            e->text = NULL;
        }
    }
    *endpoint = lookup_field(entries, count, "service", "endpoint");
    if (*endpoint == count) return 0;
    size_t written = 0;
    section = "";
    for (size_t i = 0; i < count; ++i) {
        const struct field *e = &entries[i];
        char number[32];
        if (!e->text) snprintf(number, sizeof number, "%lld", e->number);
        int change = strcmp(e->section, section);
        section = e->section;
        int n = snprintf(out + written, cap - written, "%s%s%s%s%s=%s", i ? "\n" : "",
                         change ? "[" : "", change ? section : "", change ? "]\n" : "",
                         e->key, e->text ? e->text : number);
        if (n < 0 || (size_t)n >= cap - written) return 0;
        written += (size_t)n;
    }
    return written;
}

size_t frame_input(struct echo_frame *f, const uint8_t *data, size_t n) {
    if (!n || f->ready) return 0;
    size_t len = f->have ? f->data[0] : data[0];
    if (len == 0 || len >= sizeof f->data) return 0;
    size_t left = len + 1 - f->have;
    if (n > left) n = left;
    memcpy(f->data + f->have, data, n);
    f->have += n;
    f->ready = n == left;
    return n;
}

int frame_ack(struct echo_frame *f, size_t n) {
    if (!f->ready || n > f->have - f->sent) return 0;
    f->sent += n;
    if (f->sent == f->have) {
        f->ready = 0;
        f->sent = f->have = 0;
    }
    return 1;
}

static int apply(struct mux *m, unsigned kind, unsigned id, unsigned value, int sending) {
    if (!id || id > 16) return 0;
    struct channel *c = &m->streams[id - 1];
    if (kind == syn) {
        if (c->open || value || (id & 1) != (sending == m->odd)) return 0;
        *c = (struct channel){64, 64, 1};
        return 1;
    }
    if (!c->open || !value || value > 64) return 0;
    unsigned *credit = (kind == data_frame) == sending ? &c->tx : &c->rx;
    if (kind == data_frame && *credit >= value) *credit -= value;
    else if (kind == grant && *credit + value <= 64) *credit += value;
    else return 0;
    return 1;
}

size_t mux_send(struct mux *m, enum mux_kind kind, unsigned id, unsigned value,
                const uint8_t *payload, uint8_t wire[67]) {
    if ((kind == data_frame) != (payload != NULL) || !apply(m, kind, id, value, 1)) return 0;
    wire[0] = kind;
    wire[1] = id;
    wire[2] = value;
    if (payload) memcpy(wire + 3, payload, value);
    return 3 + (payload ? value : 0);
}

int mux_step(struct mux *m, const uint8_t *data, size_t n) {
    if (n > sizeof m->inbox - m->used) return -1;
    memcpy(m->inbox + m->used, data, n);
    m->used += n;
    if (m->used < 3) return 0;
    unsigned kind = m->inbox[0], value = m->inbox[2];
    size_t len = 3 + (kind == data_frame ? value : 0);
    if (len > sizeof m->inbox || m->used > len) return -1;
    if (m->used < len) return 0;
    m->used = 0;
    return apply(m, kind, m->inbox[1], value, 0) ? 1 : -1;
}
