#include "elab.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); exit(1); } } while (0)

/* Test-only statement provider: make one conclusion strictly stronger.
   In each theorem the original bound can be attained, so this is false. */
Id original(size_t i);
static size_t corrupt = SIZE_MAX;
static int adversary;

static Id strengthen(Id i) {
    Term t = terms[i];
    if (t.kind == IMP) return mk(IMP,t.a,strengthen(t.b));
    if (t.kind == BOTH) return mk(BOTH,strengthen(t.a),t.b);
    if (t.kind == EQ64) return mk(EQ64,t.a,number(0));
    return mk(t.kind,mk(SUCC,t.a,0),t.b);
}

Id statement(size_t i) {
    Id x = mk(X,0,0), y = mk(Y,0,0), zero = number(0), one = number(1);
    switch (adversary) {
    case 1: return mk(LE,mk(SUCC,mk(SUB,zero,one),0),zero);
    case 2: return mk(EQ64,mk(BAND,x,y),x);
    case 3: return mk(IMP,mk(LE,x,zero),mk(EQ,x,zero));
    case 4: return mk(LE,mk(SUCC,x,0),x);
    case 5: return mk(IMP,mk(LE,zero,x),mk(LE,zero,x));
    default: return i == corrupt ? strengthen(original(i)) : original(i);
    }
}

static void malformed_scripts(const char *script) {
    Proof p;
    char bad[8192];
    const char *errors[] = { "admit", "refl", "induction y auto", "induction x { auto }",
                             "split auto", "intro auto", "induction x { auto } { refl }" };
    const char *rest = strchr(script,'\n');
    CHECK(rest);
    for (size_t i = 0; i < sizeof errors / sizeof *errors; ++i) {
        snprintf(bad,sizeof bad,"add_zero %s%s",errors[i],rest);
        CHECK(!elaborate(bad,&p,NULL));
    }
    snprintf(bad,sizeof bad,"%s admit",script);
    CHECK(!elaborate(bad,&p,NULL));
    CHECK(!elaborate("",&p,NULL));
}

int main(void) {
    char script[4096];
    size_t n = fread(script,1,sizeof script,stdin);
    CHECK(n < sizeof script && !ferror(stdin));
    script[n] = 0;
    Proof proof, again;
    CHECK(elaborate(script,&proof,NULL));
    CHECK(verify(proof.data,proof.n));
    CHECK(elaborate(script,&again,NULL));
    CHECK(proof.n == again.n && !memcmp(proof.data,again.data,proof.n));
    malformed_scripts(script);
    for (size_t i = 0; i < theorem_count; i++) {
        corrupt = i;
        CHECK(!verify(proof.data,proof.n));
        CHECK(!elaborate(script,&again,NULL));
    }
    corrupt = SIZE_MAX;
    CHECK(proof.n < MAX_PROOF);
    proof.data[proof.n] = REFL;
    CHECK(!verify(proof.data,proof.n+1));
    CHECK(!verify(proof.data,MAX_PROOF+1));
    for (size_t i = 0; i < proof.n; ++i) {
        CHECK(!verify(proof.data,i));
        uint8_t saved = proof.data[i];
        proof.data[i] = 0;
        CHECK(!verify(proof.data,proof.n));
        /* Alternate valid derivations must still reject every false claim. */
        for (int c = 1; c <= UINT8_MAX; ++c) {
            proof.data[i] = (uint8_t)c;
            if (c != saved && verify(proof.data,proof.n)) {
                for (corrupt = 0; corrupt < theorem_count; ++corrupt)
                    CHECK(!verify(proof.data,proof.n));
                corrupt = SIZE_MAX;
            }
        }
        proof.data[i] = saved;
    }
    CHECK(verify(proof.data,proof.n));
    adversary = 1; CHECK(start(0) && !step(CLOSE)); /* truncated subtraction */
    adversary = 2; CHECK(start(0) && !step(BIT_CASES)); /* second variable */
    adversary = 3; CHECK(start(0) && step(INTRO) && !step(INDUCT_X));
    adversary = 4; CHECK(start(0) && !step(CLOSE_DOUBLE)); /* integer rounding */
    adversary = 5; CHECK(start(0) && step(INTRO) && step(USE) && !step(REFL));
    CHECK(start(0) && step(INTRO) && !step(USE+1));
    puts("PASS: scripts, false statements, certificate mutations and rule boundaries");
    return 0;
}
