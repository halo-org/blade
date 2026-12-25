#ifndef BLADE_COMMON_H
#define BLADE_COMMON_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>

enum { SOURCE_MAX = 65536, NODE_MAX = 8192, INPUTS = 16, CELLS = 64,
       MAX_STEPS = 100000, STACK_MAX = 131072, IMAGE_MAX = 131072 };
typedef struct {
    char text[48];
    int end, offset;
    bool list, literal;
    uint64_t number;
} Syntax;
extern Syntax ast[NODE_MAX];
extern unsigned witness;
extern int domain, cells;
extern uint64_t stack_limit, helper_limit;
_Noreturn void reject(int node, const char *reason, uint64_t left, uint64_t right);
void read_s1(const char *source, size_t n);
static inline bool is(int node, const char *word) { return !strcmp(ast[node].text, word); }
static inline bool same_name(int x, int y) { return is(x, ast[y].text); }
#define CHILDREN(i, n) for (int i = (n)+1; i < ast[n].end; i = ast[i].end)
int child(int node, int index);
uint64_t numeric(int node);

/* Universal over the entire entry ABI, not sampling. One observable result
   per admitted argc-1; cells are private workspace, never host pointers. */
typedef struct { uint64_t result, words[CELLS]; unsigned steps; } Observation;
extern Observation expected[INPUTS];
extern unsigned obligations, certificates, machine_steps, symbol_bytes;
void derive(void);
void verify(void);
void require_order(int node, const char *reason, uint64_t a, uint64_t b, bool strict);
size_t pack_elf(uint8_t *elf, const void *machine, size_t size);
void validate_elf(const uint8_t *elf, size_t size);
void sha_hex(char out[65], const void *data, size_t n);
#endif
