#ifndef BLADE_FRONT_H
#define BLADE_FRONT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Preorder including explicit closing tokens. end is the exclusive subtree
// boundary. Positions are trivia, not part of the abstract tree.
typedef struct { uint32_t pos, len, end, token; } Event;
typedef struct {
    const unsigned char *text;
    Event *events;
    uint32_t count, capacity, bytes;
} Ast;

// Zero-initialize Ast before first use. Input remains borrowed on success.
bool front(Ast *out, const unsigned char *src, size_t n);
// Write into disjoint storage. An accepted input's size always suffices.
size_t compact(const Ast *tree, unsigned char *dst, size_t capacity);
#endif
