#ifndef BLADE_WPO_H
#define BLADE_WPO_H
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdbool.h>

#define CHECK(p) do { if (!(p)) { fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#p); abort(); } } while (0)
typedef uint32_t Id;
typedef uint64_t Word;
/* A function is one flat vector of SSA rows. Values use earlier row IDs.
 * BLOCK labels are separate dense IDs. JUMP passes parallel scalar operands
 * to the target's PARAMs. BR branches to two parameterless blocks. Verified
 * inputs have one terminal RET, immutable reads and non-addressable pairs. */
typedef enum {
    DEAD, ARG, K, ADD, SUB, MUL, XOR, AND, LT, PICK, BYTE,
    PAIR, FST, SND, CALL, ICALL, BLOCK, PARAM, BR, JUMP, RET
} Op;
typedef struct {
    Word imm;                 /* literal, arg/param index, callee or label */
    Id v[4], other;           /* BR false label in other */
    uint8_t op, n, hot;
} Row;
typedef struct {
    Row *r;
    Id n, cap, labels;
    unsigned argc;
    bool pair, root, target;
} Fn;
typedef struct { Fn *f; Id n, cap; } Program;
typedef struct {
    unsigned small, bonus;   /* charged body rows allowed at cold/hot sites */
    unsigned growth, clone;  /* extra rows and copied rows, % of input */
} Policy;
typedef struct {
    Id before, after, sites, fields, constants, dead_args, devirt, recursive;
    Id peak, copied, row_limit, copy_limit;
} Stats;
Id add_fn(Program *, unsigned argc, bool pair, bool root);
Id append(Fn *, Row);
Id rows(const Program *);
void release(Program *);
Stats optimize(Program *, Policy);
#endif
