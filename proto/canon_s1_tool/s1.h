#ifndef S1_H
#define S1_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#define S1_MAX_BYTES (1u << 24)
#define S1_MAX_DEPTH 256u

#include <string.h>
#include "table.h"

/* Preorder: head text at [pos,pos+len); descendants in [index+1,end).
   Flat width includes the parentheses of a list, even a childless one. */
typedef struct {
    uint32_t pos, len, end, flat;
    enum Token rule;
} Node;

typedef struct {
    bool core;
    const char *src;
    Node *nodes;
    uint32_t count, tokens, capacity, cursor, size;
} Tree;

bool parse(Tree *t, const char *src, size_t size);
void format(const Tree *t, FILE *out, bool specs_only);

#endif
