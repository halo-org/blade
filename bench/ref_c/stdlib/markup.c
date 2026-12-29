#include "markup.h"

/* The longest token in these fixtures fits in one staging buffer. */
struct token { uint8_t bytes[128]; size_t n; };

static void append(struct token *t, const char *s) {
    size_t n = strlen(s);
    check(n <= sizeof t->bytes - t->n, "markup fixture length");
    memcpy(t->bytes+t->n, s, n);
    t->n += n;
}

static int escape(struct token *t, const uint8_t *s, size_t n, int attr) {
    if (scalar_count(s, n) == SIZE_MAX) return 0;
    for (size_t i = 0; i < n; ++i) {
        uint8_t b = s[i];
        if ((b < 32 && b != '\n' && b != '\r' && b != '\t') || b == 127) return 0;
        if (b == '<') append(t, "&lt;");
        else if (b == '>') append(t, "&gt;");
        else if (b == '&') append(t, "&amp;");
        else if (attr && b == '"') append(t, "&quot;");
        else if (attr && b == '\'') append(t, "&#39;");
        else {
            check(t->n < sizeof t->bytes, "markup fixture bytes");
            t->bytes[t->n++] = b;
        }
    }
    return 1;
}

static struct mark_result fail(const struct mark_writer *w, enum mark_status code) {
    return (struct mark_result){code, w->used, 0};
}

static struct mark_result commit(struct mark_writer *w, uint8_t *out, size_t cap,
                                 const struct token *t) {
    uint64_t end = w->used + t->n;
    if (end < w->used) return fail(w, mark_overflow);
    if (!w->measuring) {
        if (end > cap) return (struct mark_result){mark_space, w->used, end};
        memcpy(out+w->used, t->bytes, t->n);
    }
    w->used = end;
    return (struct mark_result){mark_ok, end, end};
}

static int known(const char *tag) {
    return !strcmp(tag, "span") || !strcmp(tag, "div") || !strcmp(tag, "br");
}

struct mark_result mark_open(struct mark_writer *w, uint8_t *out, size_t cap,
                             const char *tag, const struct mark_attr *attrs, size_t count) {
    if (!w->measuring && w->used > cap) return fail(w, mark_state);
    if (!known(tag)) return fail(w, mark_tag);
    if (*tag == 'd' && w->depth && w->tags[w->depth-1] != 'd') return fail(w, mark_context);
    if (*tag != 'b' && w->depth == 32) return fail(w, mark_depth);
    if (count > 8) return fail(w, mark_limit);
    struct token t = {.n=0};
    append(&t, "<");
    append(&t, tag);
    for (size_t i = 0; i < count; ++i) {
        const char *key = attrs[i].key;
        if (strcmp(key, "class") && strcmp(key, "title")) return fail(w, mark_attr);
        for (size_t j = 0; j < i; ++j)
            if (!strcmp(attrs[j].key, key)) return fail(w, mark_duplicate);
        append(&t, " ");
        append(&t, key);
        append(&t, "=\"");
        if (!escape(&t, attrs[i].value, attrs[i].size, 1)) return fail(w, mark_bytes);
        append(&t, "\"");
    }
    append(&t, ">");
    struct mark_result r = commit(w, out, cap, &t);
    if (r.code == mark_ok && *tag != 'b') w->tags[w->depth++] = *tag;
    return r;
}

struct mark_result mark_text(struct mark_writer *w, uint8_t *out, size_t cap,
                             const uint8_t *s, size_t size) {
    if (!w->measuring && w->used > cap) return fail(w, mark_state);
    struct token t = {.n=0};
    if (!escape(&t, s, size, 0)) return fail(w, mark_bytes);
    return commit(w, out, cap, &t);
}

struct mark_result mark_close(struct mark_writer *w, uint8_t *out, size_t cap, const char *tag) {
    if (!w->measuring && w->used > cap) return fail(w, mark_state);
    if (!known(tag)) return fail(w, mark_tag);
    if (!w->depth || w->tags[w->depth-1] != *tag) return fail(w, mark_mismatch);
    struct token t = {.n=0};
    append(&t, "</");
    append(&t, tag);
    append(&t, ">");
    struct mark_result r = commit(w, out, cap, &t);
    if (r.code == mark_ok) --w->depth;
    return r;
}

struct mark_result mark_finish(const struct mark_writer *w) {
    if (w->depth) return fail(w, mark_unclosed);
    return (struct mark_result){mark_ok, w->used, w->used};
}
