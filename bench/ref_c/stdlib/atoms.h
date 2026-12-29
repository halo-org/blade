#ifndef STDLIB_ATOMS_H
#define STDLIB_ATOMS_H

#include "reference.h"

/* Event spans are half open. Both parentheses report their enclosing depth. */
struct node_span { size_t begin, end, depth; };
enum node_kind { node_open=1, node_close, node_word, node_string, node_end,
                 node_byte, node_escape, node_gap, node_extra, node_list,
                 node_quote, node_limit };
enum node_kind read_node(const char *s, size_t n, size_t limit,
                         size_t *pos, size_t *depth, struct node_span *span);

#endif
