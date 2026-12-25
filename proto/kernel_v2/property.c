#include "kernel.h"
#include <stdio.h>
#include <stdlib.h>

static Arena scratch;
static size_t verified;

static void expect(Goal *g, uint8_t mask, int ok) {
    const uint8_t proof[] = { BLAST, 0, mask };
    if (!!check_goal(g,proof,sizeof proof,&scratch) != ok) {
        fprintf(stderr, "wrong bit-vector result at case %zu\n", verified);
        exit(1);
    }
    ++verified;
}

int main(void) {
    /* A Boolean lane for each of the sixteen possible assignments. */
    Goal g = {.words=4, .atoms=1, .goal={1,0}};
    for (int i=0; i<INPUTS; ++i) g.word[i]=(Word){.op=VAR,.a=i};
    for (int i=0; i<INPUTS; ++i) {
        for (int j=0; j<INPUTS; ++j) {
            g.atom[0]=(Atom){.op=WORD_EQ,.a=i,.b=j};
            expect(&g,1,i==j);
        }
    }
    /* (x + c) - c == x. The borrow equals the carry at every cut. Moving
       even one constant bit must break the identity, including at bit 63. */
    g.words=8;
    g.word[4].op=g.word[5].op=CONST;
    g.word[6]=(Word){.op=ADD,.a=3,.b=4};
    g.word[7]=(Word){.op=SUB,.a=6,.b=5};
    for (unsigned i=0; i<64; ++i) {
        uint64_t bit=UINT64_C(1)<<i;
        uint64_t constants[]={0,UINT64_MAX,bit,~bit,UINT64_C(0xade0200256100001)};
        for (unsigned j=0; j<sizeof constants/sizeof *constants; ++j) {
            g.word[4].constant=g.word[5].constant=constants[j];
            g.atom[0]=(Atom){.op=FLAG_EQ,.a=6,.b=7};
            expect(&g,9,1);
            g.atom[0]=(Atom){.op=WORD_EQ,.a=3,.b=7};
            expect(&g,9,1);
            g.word[5].constant ^= bit;
            expect(&g,9,0);
        }
    }
    printf("bit_slice_cases=%zu\n",verified);
}
