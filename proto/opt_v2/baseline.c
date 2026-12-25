// Compile this adapter with the pinned T25 headers, not the v2 Stats ABI.
#include <t25/backend.h>

int baseline(const Module *m, Entry *entry, void **mem, size_t *capacity,
             size_t *bytes, unsigned *spills) {
    Image img;
    if (compile(m,RELEASE,&img)) return -1;
    *entry = img.run;
    *mem = img.mem;
    *capacity = img.capacity;
    *bytes = img.bytes;
    *spills = img.stats.spills;
    return 0;
}
