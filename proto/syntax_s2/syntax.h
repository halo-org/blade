#include <stddef.h>
#include <stdint.h>
#include "tags.h"

// Preorder tree. Leaves borrow token bytes; branches span complete subtrees.
typedef struct {
    const char *text;
    uint32_t length;
    enum Tag tag;
} Node;

typedef struct {
    Node *nodes;
    size_t count, capacity, tokens, error;
} Tree;

int parse(Tree *tree, const char *input, size_t length);
char *format(const Tree *tree, unsigned *audit);
