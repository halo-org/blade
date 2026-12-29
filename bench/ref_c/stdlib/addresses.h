#ifndef BLADE_REF_ADDRESSES_H
#define BLADE_REF_ADDRESSES_H

#include "paths.h"

struct address_parts {
    struct part scheme, authority, user, host, port, path, query, fragment;
    unsigned number;
};

int split_address(const char *s, size_t n, struct address_parts *result);

#endif
