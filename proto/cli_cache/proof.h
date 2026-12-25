#ifndef BLADE_PROOF_CACHE_H
#define BLADE_PROOF_CACHE_H

#include "digest.h"

enum { NAMES = 32, EXPORTS = 16, IMPORTS = 16, STACK = 64, STEPS = 1<<24 };
typedef uint64_t Word;
typedef struct {
    char name[NAMES];
    Word width, align, stride;       /* unsigned scalar bytes and array layout */
    Word input, lo, hi;             /* [0,input] -> [lo,hi] */
    Word fuel, stack;               /* including imported calls */
} Contract;
typedef struct { char name[NAMES]; Digest id; } Import;
typedef struct {
    char name[NAMES];
    Digest manifest;                /* pinned public trust manifest root */
    Word imports, exports;
    Import dep[IMPORTS];
    Contract fn[EXPORTS];
} Interface;
typedef struct { Interface api; Digest id; } Public;

/* .biface BIF/1: name, manifest, imports(name,id), exports(Contract).
 * Counts and words are shortest ULEB128. Names are length-prefixed ASCII
 * identifiers. Lists are strictly sorted by name. Digests are 32 raw bytes.
 * .bproof BPF/1: public id then one END-terminated proof per export.
 * The compiler pins SHA-256("BCO\1" || ordered instruction bytes, including
 * END, excluding proof-only RANGE). The checker reconstructs it in stream. */
typedef enum {
    END, ARG, ADD, SUB, MUL, DUP, CONST, CALL, RANGE
} Rule; /* CONST x | CALL import export | RANGE lo hi */

typedef struct { uint8_t *data; size_t size, cap; } Buffer;
typedef struct { Buffer buf; SHA256 body; } Encoder;
bool put_interface(Buffer *buf, const Interface *api);
bool begin_proof(Encoder *e, Buffer buf, Digest public_id);
bool step(Encoder *e, Rule op, Word x, Word y);

/* Source returns 1..cap bytes, 0 at EOF, -1 on failure. No seeking. */
typedef struct { int (*read)(void *ctx, uint8_t *dst, size_t cap); void *ctx; } Source;
bool get_interface(Source src, Public *out);

/* Dependencies are outputs of successful build actions, not arbitrary
 * .biface files. A receipt is trusted local state (or an authenticated
 * action result), never a self-authenticating assertion from a proof. */
typedef struct {
    const Public *self;
    const Public *dep[IMPORTS];
    size_t n;
    Digest policy, body;
} Job;
typedef struct { Digest key, proof; bool valid; } Receipt;
bool replay(Source proof, const Job *job, Receipt *out);
/* Lookup with immutable CAS content IDs. Do not present mutable paths as IDs. */
bool cache_hit(const Receipt *cache, size_t count, const Job *job, Digest proof);

#endif
