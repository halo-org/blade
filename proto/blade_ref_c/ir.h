#ifndef BLADE_IR_H
#define BLADE_IR_H
#include "common.h"
#include "backend.h"

enum Type { INFER, U8, U64, BOOLEAN, ARRAY_TYPE, BYTE_ARRAY = ARRAY_TYPE + CELLS + 1 };
/* Storage is word-wide even for u8 elements; their arithmetic remains u8. */
static inline int extent(int t) { return t - (t >= BYTE_ARRAY ? BYTE_ARRAY : ARRAY_TYPE); }
static inline int element(int t) { return t >= BYTE_ARRAY ? U8 : U64; }
enum Relation { NONE, BELOW, AT_MOST, EQUAL, DIFFERENT };
typedef struct {
    int node, type;
    enum Relation relation;
    int left, right;
} Site;
typedef struct {
    int node, name, result, body, requires, ensures;
    int arity, param[3], type[3];
    bool writes[3];
    uint64_t fuel;
    Site site[NV];
} Function;
extern Module mir;
extern Function function[NF];
void symbolic(const Fn *f, const uint8_t *code, size_t n);
#endif
