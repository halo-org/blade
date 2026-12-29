#ifndef BLADE_REF_RESPOUT_H
#define BLADE_REF_RESPOUT_H

#include "reference.h"

struct reply_atom {
    uint8_t tag;
    int64_t value;
    const uint8_t *text;
    size_t length;
};

/* Return the encoded size for a complete tree. Publish only if it fits. */
size_t format_reply(const struct reply_atom *tree, size_t count, uint8_t *out, size_t room);

#endif
