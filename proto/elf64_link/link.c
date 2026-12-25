#include "link.h"
#include <string.h>

/* No host ELF structures, linker, or allocation. */
enum { BASE = 0x400000, PAGE = 4096, EH = 64, PH = 56, BUCKETS = 2*MAX_SYMBOLS, CACHE = 4*MAX_SYMBOLS };
static uint64_t align_up(uint64_t x, uint64_t a) { return (x+a-1) & ~(a-1); }
static void put(uint8_t *dst, uint64_t x, int width) {
    for (int j = 0; j < width; ++j) dst[j] = (uint8_t)(x >> (j*8));
}

static void header(uint8_t *p, uint64_t entry, int nload) {
    p[0] = 0x7f; p[1] = 'E'; p[2] = 'L'; p[3] = 'F';
    p[4] = 2; p[5] = 1; p[6] = 1; /* ELF64, LSB, current */
    put(p+16, 2, 2); put(p+18, 62, 2); put(p+20, 1, 4);
    put(p+24, entry, 8); put(p+32, EH, 8);
    put(p+52, EH, 2); put(p+54, PH, 2); put(p+56, nload, 2);
}

static void load(uint8_t *p, int flags, uint64_t off, uint64_t va,
                 uint64_t filesz, uint64_t memsz) {
    put(p, 1, 4); put(p+4, flags, 4); put(p+8, off, 8);
    put(p+16, va, 8); put(p+24, va, 8);
    put(p+32, filesz, 8); put(p+40, memsz, 8); put(p+48, PAGE, 8);
}

typedef struct {
    Layout *out;
    int bucket[BUCKETS], next[MAX_SYMBOLS], queue[MAX_SYMBOLS];
    /* Reuse the BFS target stream while patching. Cache exhaustion only
       costs another lookup, not a limit on the number of relocations. */
    uint16_t cached[CACHE];
    size_t cursor;
} Index;

/* Scope 0 denotes an exported symbol. Chains use index+1, zero for nil. */
static unsigned hash(const char *name) {
    unsigned h = 0;
    while (*name) h = (h ^ (uint8_t)*name++) * 16777619u;
    return h % BUCKETS;
}

static int lookup(const Index *idx, int scope, unsigned h, const char *name) {
    for (int k = idx->bucket[h ^ (unsigned)scope]; k; k = idx->next[k-1]) {
        const Placement *p = &idx->out->map[k-1];
        if ((p->def->local ? p->module : 0) == scope && !strcmp(name,p->def->name))
            return k-1;
    }
    return -1;
}

static int resolve(const Index *idx, int module, const char *name) {
    unsigned h = hash(name);
    int id = lookup(idx,module,h,name);
    return id >= 0 ? id : lookup(idx,0,h,name);
}

static enum LinkError define(Index *idx, int module, const Symbol *s) {
    Layout *out = idx->out;
    if (!s->name || !*s->name || (unsigned)s->section > BSS || !s->length ||
        !s->align || s->align > PAGE || (s->align & (s->align-1)) ||
        (s->section == BSS ? s->bytes || s->count : !s->bytes) ||
        (s->count && !s->relocs)) return BAD_SYMBOL;
    if (s->count > s->length/4) return BAD_RELOC;
    uint64_t end = 0;
    for (uint32_t j = 0; j < s->count; ++j) {
        const Reloc *r = &s->relocs[j];
        if ((unsigned)r->kind > ABS64 || !r->target || !*r->target ||
            r->offset < end) return BAD_RELOC;
        end = (uint64_t)r->offset + (r->kind == ABS64 ? 8 : 4);
        if (end > s->length) return BAD_RELOC;
    }
    int scope = s->local ? module : 0;
    unsigned h = hash(s->name);
    if (lookup(idx,scope,h,s->name) >= 0) return DUPLICATE;
    h ^= (unsigned)scope;
    int i = (int)out->count++;
    out->map[i] = (Placement){s, 0, 0, module, false};
    idx->next[i] = idx->bucket[h];
    idx->bucket[h] = i+1;
    if (s->section != BSS) out->input_bytes += s->length;
    return OK;
}

static void mark(Index *idx, int i) {
    Layout *out = idx->out;
    if (!out->map[i].live) {
        out->map[i].live = true;
        idx->queue[out->live++] = i;
    }
}

static enum LinkError reachable(Index *idx, int entry) {
    Layout *out = idx->out;
    mark(idx,entry);
    for (size_t j = 0; j < out->live; ++j) {
        Placement p = out->map[idx->queue[j]];
        for (uint32_t k = 0; k < p.def->count; ++k) {
            const Reloc *r = &p.def->relocs[k];
            int target = resolve(idx,p.module,r->target);
            if (target < 0) return UNDEFINED;
            if (r->kind == REL32 && out->map[target].def->section != TEXT)
                return BAD_RELOC;
            if (idx->cursor < CACHE) idx->cached[idx->cursor++] = (uint16_t)target;
            mark(idx,target);
        }
    }
    return OK;
}

/* Total span is bounded by MAX_SYMBOLS * (UINT32_MAX + PAGE), below
   2^45. Both target and place fit in signed 64 bits before addends. */
static uint64_t place(Layout *out, enum Section section, uint64_t va, uint64_t bias) {
    for (size_t i = 0; i < out->count; ++i) {
        Placement *p = &out->map[i];
        const Symbol *s = p->def;
        if (!p->live || s->section != section) continue;
        p->address = align_up(va,s->align);
        p->file_offset = section == BSS ? UINT64_MAX : p->address-bias;
        va = p->address + s->length;
    }
    return va;
}

static enum LinkError patch(Index *idx, Placement p, uint8_t *dst) {
    for (uint32_t i = 0; i < p.def->count; ++i) {
        const Reloc *r = &p.def->relocs[i];
        int id = idx->cursor < CACHE ? idx->cached[idx->cursor++]
                                     : resolve(idx,p.module,r->target);
        int64_t target = (int64_t)idx->out->map[id].address;
        if (r->kind == ABS64) {
            if (r->addend < -target) return OUT_OF_RANGE;
            put(dst+r->offset,(uint64_t)target+(uint64_t)r->addend,8);
        } else {
            int64_t delta = target - (int64_t)(p.address+r->offset+4);
            if (r->addend < INT32_MIN-delta || r->addend > INT32_MAX-delta)
                return OUT_OF_RANGE;
            put(dst+r->offset,delta+r->addend,4);
        }
    }
    return OK;
}

enum LinkError link_elf(const Module *modules, size_t n, uint8_t *image,
                        size_t capacity, Layout *out) {
    if (!modules || !out || !image) return BAD_SYMBOL;
    if (n > MAX_SYMBOLS) return TOO_MANY;
    Index idx;
    idx.out = out;
    idx.cursor = 0;
    memset(idx.bucket,0,sizeof(idx.bucket));
    out->size = out->count = out->live = 0;
    out->input_bytes = out->dead_bytes = out->dead_bss = 0;
    for (size_t m = 0; m < n; ++m) {
        Module mod = modules[m];
        if (mod.count > MAX_SYMBOLS-out->count) return TOO_MANY;
        if (mod.count && !mod.symbols) return BAD_SYMBOL;
        for (size_t j = 0; j < mod.count; ++j) {
            enum LinkError e = define(&idx,(int)m+1,&mod.symbols[j]);
            if (e) return e;
        }
    }
    int entry = lookup(&idx,0,hash("_start"),"_start");
    if (entry < 0 || out->map[entry].def->section != TEXT) return NO_ENTRY;
    enum LinkError err = reachable(&idx,entry);
    if (err) return err;
    bool data = false, bss = false;
    for (size_t i = 0; i < out->count; ++i) {
        Placement p = out->map[i];
        if (!p.live) {
            if (p.def->section == BSS) out->dead_bss += p.def->length;
            else out->dead_bytes += p.def->length;
        } else {
            data |= p.def->section == DATA;
            bss |= p.def->section == BSS;
        }
    }
    int phnum = data || bss ? 2 : 1;
    uint64_t va = place(out,TEXT,BASE+EH+phnum*PH,BASE);
    uint64_t rx = place(out,RODATA,va,BASE)-BASE;
    /* Keep file offsets packed. A partial final RX page is mapped privately
       at a distinct RW address with the same page offset. For pure BSS use
       a page-aligned anonymous mapping, never a partial file page. */
    uint64_t off = data ? rx : 0;
    uint64_t rw = align_up(BASE+rx,PAGE) + off%PAGE;
    uint64_t end = place(out,DATA,rw,rw-off);
    uint64_t limit = place(out,BSS,end,0);
    uint64_t length = rx + (end-rw);
    if (length > capacity) return NO_SPACE;
    memset(image,0,(size_t)length);
    header(image,out->map[entry].address,phnum);
    load(image+EH,5,0,BASE,rx,rx);
    if (phnum == 2) load(image+EH+PH,6,off,rw,end-rw,limit-rw);
    idx.cursor = 0;
    for (size_t j = 0; j < out->live; ++j) {
        Placement p = out->map[idx.queue[j]];
        if (p.def->section == BSS) continue;
        uint8_t *dst = image+p.file_offset;
        memcpy(dst,p.def->bytes,p.def->length);
        err = patch(&idx,p,dst);
        if (err) return err;
    }
    out->size = (size_t)length;
    return OK;
}
