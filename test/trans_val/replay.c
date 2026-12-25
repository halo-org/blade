/* Independent consumer: link only the checker, the trusted MIR and the
 * compiled functions. Neither the search implementation nor any inferred
 * invariant from its process is available here except on the wire. */
#include "tv.h"
#include <stdio.h>
#include <string.h>
#include "corpus.h"

typedef struct {
    const char *name;
    const Byte *begin, *end;
    TvMir mir;
} Obligation;
#define OBLIGATION(f) {#f,__start_fn_##f,__stop_fn_##f,{mir_##f,COUNT(mir_##f)}},
static const Obligation claims[] = { ALL(OBLIGATION) };

static int size16(void) {
    int a=getchar(), b=getchar();
    return a==EOF || b==EOF ? -1 : a + (b<<8);
}

/* TVC/1 records in corpus order: u16le length + native bytes, followed by
 * u16le length + certificate. Never execute or trust code from the stream. */
static int read_claim(TvCode code, TvCert *proof) {
    int n=size16();
    if (n<0 || (size_t)n!=code.count) return 0;
    for (size_t i=0; i<code.count; ++i)
        if (getchar()!=code.bytes[i]) return 0;
    n=size16();
    if (n<0 || (size_t)n>sizeof proof->bytes) return 0;
    proof->size=(size_t)n;
    return fread(proof->bytes,1,proof->size,stdin)==proof->size;
}

static int negative_tests(TvMir mir, TvCode code, TvCert *proof) {
    size_t size=proof->size;
    for (size_t i=0; i<size; ++i) {
        proof->bytes[i]^=128;
        if (!tv_check(mir,code,proof)) return 0;
        proof->bytes[i]^=128;
    }
    /* Every truncated certificate, extra byte and truncated native body. */
    for (proof->size=0; proof->size<size; ++proof->size)
        if (!tv_check(mir,code,proof)) return 0;
    proof->size=size+1;
    if (!tv_check(mir,code,proof)) return 0;
    proof->size=size;
    for (size_t n=0; n<code.count; ++n) {
        TvCode cut=code;
        cut.count=n;
        if (!tv_check(mir,cut,proof)) return 0;
    }
    return 1;
}

int main(void) {
    char magic[4];
    if (fread(magic,1,4,stdin)!=4 || memcmp(magic,"TVC\1",4)) return 2;
    size_t rejected=0;
    for (size_t j=0; j<COUNT(claims); ++j) {
        const Obligation *f=claims+j;
        uintptr_t base=(uintptr_t)f->begin;
        TvCode code={f->begin,(uintptr_t)f->end-base,base};
        TvCert cert={0};
        if (!read_claim(code,&cert)) return 2;
        const char *why=tv_check(f->mir,code,&cert);
        if (why) { fprintf(stderr,"%s: %s\n",f->name,why); return 1; }
        if (!negative_tests(f->mir,code,&cert)) {
            fprintf(stderr,"accepted invalid proof or code for %s\n",f->name);
            return 1;
        }
        rejected+=2*cert.size+1+code.count;
    }
    if (getchar()!=EOF || ferror(stdin)) return 2;
    printf("independent_replay=%zu invalid_inputs_rejected=%zu\n",COUNT(claims),rejected);
    return 0;
}
