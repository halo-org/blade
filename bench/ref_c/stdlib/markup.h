#ifndef BLADE_REF_MARKUP_H
#define BLADE_REF_MARKUP_H

#include "reference.h"

enum mark_status {
    mark_ok, mark_depth, mark_state, mark_space, mark_overflow, mark_limit,
    mark_tag, mark_attr, mark_duplicate, mark_bytes, mark_url, mark_context,
    mark_mismatch, mark_unclosed
};
struct mark_result { enum mark_status code; uint64_t used, required; };
struct mark_attr { const char *key; const uint8_t *value; size_t size; };
struct mark_writer { uint64_t used; unsigned depth; int measuring; char tags[32]; };

struct mark_result mark_open(struct mark_writer *w, uint8_t *out, size_t cap,
                             const char *tag, const struct mark_attr *attrs, size_t count);
struct mark_result mark_text(struct mark_writer *w, uint8_t *out, size_t cap,
                             const uint8_t *s, size_t size);
struct mark_result mark_close(struct mark_writer *w, uint8_t *out, size_t cap, const char *tag);
struct mark_result mark_finish(const struct mark_writer *w);

#endif
