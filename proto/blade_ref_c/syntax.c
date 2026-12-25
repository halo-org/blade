#include "s1.h"
#include "common.h"
#include <stdlib.h>
#include <errno.h>

Syntax ast[NODE_MAX];

void read_s1(const char *source, size_t n) {
    Tree tree = {0};
    if (!parse(&tree, source, n)) {
        ast[0].offset = tree.cursor;
        free(tree.nodes);
        reject(0, "syntax", tree.cursor, n);
    }
    if (tree.count >= NODE_MAX) reject(0, "node.limit", tree.count, NODE_MAX);
    for (uint32_t i = 0; i < tree.count; i++) {
        Node token = tree.nodes[i];
        Syntax *s = &ast[i+1];
        s->offset = token.pos;
        s->end = token.end + 1;
        s->list = token.flat > token.len;
        if (token.len >= sizeof s->text) reject(i+1, "name.limit", token.len, sizeof s->text);
        memcpy(s->text, source + token.pos, token.len);
        if (token.rule == INTEGER) {
            errno = 0;
            s->number = strtoull(s->text, NULL, 0);
            if (errno) reject(i+1, "integer.overflow", 0, UINT64_MAX);
            s->literal = true;
        }
    }
    free(tree.nodes);
}

int child(int node, int index) {
    CHILDREN(i, node) if (!index--) return i;
    reject(node, "arity", index, 0);
}

uint64_t numeric(int node) {
    if (!ast[node].literal) reject(node, "constant.required", 0, 0);
    return ast[node].number;
}
