#include "manifest.h"

size_t run_end(const Image *img, size_t begin, size_t limit) {
    size_t end = begin+1;
    while (end < limit && img->mark[end] == img->mark[begin]) ++end;
    return end;
}
static void append(Manifest *m, const void *data, size_t n) {
    if (m->used > MAX_MANIFEST || n > MAX_MANIFEST-m->used) {
        m->used = MAX_MANIFEST+1;
        return;
    }
    memcpy(m->bytes+m->used,data,n);
    m->used += n;
}
static void number(Manifest *m, uint64_t x, unsigned width) {
    uint8_t buf[8];
    for (unsigned i = 0; i < width; ++i) buf[i] = x >> (8*i);
    append(m,buf,width);
}
int record(Manifest *m, const Image *img, const Policy *policy, Proof proof) {
    if (!certified(proof) || policy->known || policy->count > UINT16_MAX) return 0;
    m->used = m->checked = m->assumed = 0;
    append(m,"BLAUDIT1",8);
    number(m,img->length,8);
    number(m,img->entry,8);
    append(m,img->hash.bytes,32);
    number(m,policy->secret,2);
    number(m,policy->count,2);
    number(m,proof.peak,4);
    number(m,img->count,4);
    for (unsigned j = 0; j < policy->count; ++j) {
        number(m,policy->regions[j].lo,8);
        number(m,policy->regions[j].hi,8);
    }
    for (unsigned j = 0; j < img->count; ++j) {
        const Segment *s = img->rx+j;
        number(m,s->off,8);
        number(m,s->va,8);
        number(m,s->size,8);
        append(m,s->hash.bytes,32);
        for (size_t a = s->off; a < s->off+s->size;) {
            size_t b = run_end(img,a,s->off+s->size);
            uint8_t tag = img->mark[a];
            if (tag == VERIFIED) m->checked += b-a;
            else m->assumed += b-a;
            append(m,&tag,1);
            number(m,b-a,4);
            a = b;
        }
    }
    return m->used <= MAX_MANIFEST;
}
