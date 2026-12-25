#ifndef BATCH_BUNDLE_H
#define BATCH_BUNDLE_H
#include "corpus.h"

/* BVC1: LE32 magic and count, 500 SHA-256 function keys, absolute
 * int32 offsets with sentinel, then raw kernel refutations. Only used
 * words are serialized. The input program is trusted separately. */
enum { MAGIC = 0x31435642, WORDS = 2*1024*1024 };
typedef struct {
    uint32_t magic, count;
    Digest key[FUNCTIONS];
    uint32_t offset[TOTAL+1];
    int word[WORDS];
} Bundle;
_Static_assert(sizeof(int) == 4 && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__, "LE32 wire");
_Static_assert(offsetof(Bundle,word) == 8+32*FUNCTIONS+4*(TOTAL+1), "no wire padding");

static inline size_t bytes(const Bundle *b) {
    return offsetof(Bundle,word) + b->offset[TOTAL]*sizeof(int);
}
static inline Request request(const Program *p, unsigned i) {
    return p->fn[i / PER_FUNCTION].goal[i % PER_FUNCTION];
}
static inline bool replay_one(const Program *p, const Bundle *b, unsigned i) {
    unsigned start = b->offset[i], end = b->offset[i+1];
    return start < end && end <= WORDS && verify(request(p,i), b->word + start, end-start);
}
#endif
