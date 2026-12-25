#include "simd.h"

/* Untrusted candidate live-out locations. A byte pattern alone never
 * justifies a match: replay checks instruction boundaries and terms. */
int prove(const Program *p, const Code *code, Proof *out) {
    if (!out) return 0;
    out->size=0;
    if (!p || !code || code->n>sizeof code->bytes) return 0;
    Proof candidate={0};
    for (unsigned pc=0; pc+3<code->n; ++pc) {
        const uint8_t *b=code->bytes+pc;
        int packed=(b[0]==0xf3 && b[1]==15) || (b[0]==0xc5 && b[1]==0xfe);
        int mask=(b[0]==0x66 && b[1]==15) || (b[0]==0xc5 && b[1]==0xfd);
        if ((packed && b[2]==0x7f) || (mask && b[2]==0xd7) ||
            (b[0]==0x66 && b[1]==15 && b[2]==0x7e)) {
            candidate.bytes[candidate.size++]=(uint8_t)pc;
            candidate.bytes[candidate.size++]=(uint8_t)(pc>>8);
            if (p->form!=MAP || candidate.size==6) break;
        }
    }
    if (!check(p,code,&candidate)) return 0;
    *out=candidate;
    return 1;
}
