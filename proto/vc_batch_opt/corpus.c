#include "corpus.h"

void generate(Program *p, int edits) {
    for (unsigned i = 0; i < FUNCTIONS; ++i) {
        unsigned w = i%3 == 0 ? 16 : i%3 == 1 ? 32 : 64;
        Function *f = &p->fn[i];
        f->width = w;
        f->precondition = i+1;
        for (unsigned j = 0; j < PER_FUNCTION/FAMILIES; ++j) {
            unsigned k = 4*i+j, count = 2+k%8;
            Request *r = f->goal + FAMILIES*j;
            r[SLICE] = (Request){SLICE, 1u << (k%6), k};
            r[INCREMENT] = (Request){INCREMENT, w, 1+(k*7)%1024};
            r[SHIFT] = (Request){SHIFT, w, 1+(k%(w-1))};
            r[ALIGN] = (Request){ALIGN, w, 1+(k*13)%4095};
            r[COPY] = (Request){COPY, count, (k/8)%count};
        }
    }
    /* Independent scanner edits change padding, stride and page offset. */
    for (int i = 0; i < edits; ++i) {
        Function *f = &p->fn[1+2*i];
        f->precondition += 8192;
        f->goal[SLICE].arg += 8192;
        f->goal[FAMILIES+SLICE].arg += 8192;
        f->goal[INCREMENT].arg += 8192;
        f->goal[ALIGN].arg++;
    }
}

Digest function_key(const Program *p, unsigned id) {
    /* The even-numbered functions have no imports. Each odd function
     * calls its predecessor. The key covers implementation obligations,
     * own ABI/precondition, imported ABI/precondition and encoding epoch. */
    _Static_assert(sizeof(Function) == (2+3*PER_FUNCTION)*4, "packed LE32 fields");
    const Function *f = &p->fn[id];
    SHA256 h;
    sha_init(&h);
    sha_write(&h,"Blade.VC.v1",11);
    sha_write(&h,f,sizeof *f);
    if (id%2) sha_write(&h,&p->fn[id-1],2*sizeof(uint32_t));
    return sha_finish(&h);
}
