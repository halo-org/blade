#include "decode.h"

const Segment *segment(const Image *img, uint64_t pc) {
    for (unsigned i = 0; i < img->count; ++i) {
        const Segment *s = img->rx+i;
        if (pc >= s->va && pc-s->va < s->size) return s;
    }
    return NULL;
}

/* Static ET_EXEC only. No dynamic loader, executable stack, page aliasing,
   writable executable mapping or executable zero-fill. Every byte of every
   RX PT_LOAD is accounted for, even when not reachable from the entry. */
int parse(Image *img, const uint8_t *p, size_t n) {
    if (!p || n < 64 || n > MAX_FILE || le(p,7) != 0x010102464c457f ||
        le(p+16,8) != 0x1003e0002 || le(p+52,2) != 64 || le(p+54,2) != 56) return 0;
    uint64_t ph = le(p+32,8), count = le(p+56,2);
    if (!count || count > MAX_PH || ph < 64 || ph > n || count > (n-ph)/56) return 0;
    img->data = p;
    img->length = n;
    img->entry = le(p+24,8);
    img->count = 0;
    Region pages[MAX_PH];
    unsigned loads = 0;
    for (unsigned i = 0; i < count; ++i) {
        const uint8_t *h = p+ph+56*i;
        uint64_t type = le(h,4), flags = le(h+4,4);
        if (type == 2 || type == 3 || (type == 0x6474e551 && (flags & 1))) return 0;
        if (type != 1) continue;
        uint64_t off = le(h+8,8), va = le(h+16,8), size = le(h+32,8);
        uint64_t mem = le(h+40,8), align = le(h+48,8);
        if (off > n || size > n-off || mem < size || !mem || va >= (UINT64_C(1)<<47) ||
            mem > (UINT64_C(1)<<47)-va || ((va^off)&4095) ||
            (align && ((align & (align-1)) || ((va^off)&(align-1))))) return 0;
        Region r = {va>>12, ((va+mem-1)>>12)+1};
        for (unsigned j = 0; j < loads; ++j)
            if (r.lo < pages[j].hi && pages[j].lo < r.hi) return 0;
        pages[loads++] = r;
        if (!(flags & 1)) continue;
        if (flags != 5 || size != mem) return 0;
        for (unsigned j = 0; j < img->count; ++j) {
            Segment *s = img->rx+j;
            if (off < s->off+s->size && s->off < off+size) return 0;
        }
        img->rx[img->count++] = (Segment){off,va,size,sha_bytes(p+off,size)};
        memset(img->mark+off,0,size);
    }
    if (!segment(img,img->entry)) return 0;
    img->hash = sha_bytes(p,n);
    return 1;
}
