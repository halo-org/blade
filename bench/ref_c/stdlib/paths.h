#ifndef BLADE_REF_PATHS_H
#define BLADE_REF_PATHS_H

#include "reference.h"

struct part { size_t start, size; int present; };
struct item { struct part key, value; size_t next; };
struct item next_query(const uint8_t *s, size_t n, size_t pos);
size_t uri_escape(const uint8_t *s, size_t n, uint8_t *out, size_t cap);
size_t uri_unescape(const uint8_t *s, size_t n, uint8_t *out, size_t cap);
size_t clean_path(const uint8_t *s, size_t n, uint8_t *out, size_t cap, int strict);

#endif
