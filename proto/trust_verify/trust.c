#include "trust.h"
#include "model.h"

extern const uint8_t model_start[], model_end[];

static uint64_t le(const uint8_t *p, unsigned n) {
    uint64_t value = 0;
    for (unsigned i = 0; i < n; ++i) value |= (uint64_t)p[i] << (8*i);
    return value;
}
static const uint8_t *take(Slice *s, size_t n) {
    if (n > s->n) return NULL;
    const uint8_t *p = s->p;
    s->p += n;
    s->n -= n;
    return p;
}
static void add(Trust *t, const void *data, size_t n) {
    if (t->size > MAX_SIDE || n > MAX_SIDE-t->size) {
        t->size = MAX_SIDE+1;
        return;
    }
    memcpy(t->bytes+t->size,data,n);
    t->size += n;
}
static void put(Trust *t, uint64_t x, unsigned width) {
    uint8_t buf[8];
    for (unsigned i = 0; i < width; ++i) buf[i] = x >> (8*i);
    add(t,buf,width);
}

/* Static x86-64 ELF64. Require ordered, disjoint mappings, no interpreter,
   no W+X, no executable zero-fill and no aliases between RX file ranges. */
static int executable(Trust *t, Slice file) {
    const uint8_t *p = file.p;
    if (file.n < 64 || file.n > MAX_ELF || le(p,7) != 0x010102464c457f ||
        le(p+16,8) != 0x1003e0002 || le(p+52,2) != 64 || le(p+54,2) != 56) return 0;
    uint64_t ph = le(p+32,8), count = le(p+56,2), end = 0;
    if (ph < 64 || ph > file.n || count > MAX_SEG || count > (file.n-ph)/56) return 0;
    t->segments = 0;
    for (unsigned i = 0; i < count; ++i) {
        const uint8_t *h = p+ph+56*i;
        uint64_t type = le(h,4), flags = le(h+4,4);
        if (type == 2 || type == 3 || (type == 0x6474e551 && (flags&1))) return 0;
        if (type != 1) continue;
        uint64_t off = le(h+8,8), va = le(h+16,8), n = le(h+32,8);
        uint64_t mem = le(h+40,8), align = le(h+48,8);
        if (off > file.n || n > file.n-off || !mem || mem < n || va >= (UINT64_C(1)<<47) ||
            mem > (UINT64_C(1)<<47)-va || ((va^off)&4095) || va < end ||
            (align && ((align & (align-1)) || ((va^off)&(align-1))))) return 0;
        end = (va+mem+4095) & ~UINT64_C(4095);
        if (!(flags&1)) continue;
        if (flags != 5 || n != mem) return 0;
        for (unsigned j = 0; j < t->segments; ++j) {
            Segment *s = t->rx+j;
            if (off < s->offset+s->size && s->offset < off+n) return 0;
        }
        t->rx[t->segments++] = (Segment){off,va,n,sha_bytes(p+off,n)};
    }
    return t->segments > 0;
}

/* A function proof commits to its interpretation, exact relocated bytes,
   named range, MIR, and all checked (instruction length, result ID) pairs. */
static int function(Trust *t, const uint8_t *header, Region *r, const uint8_t *code,
                    Digest code_hash, Slice *bundle) {
    if (bundle->n < 2) return 0;
    size_t n = 2 + bundle->p[0]*OP_BYTES;
    const uint8_t *mir = take(bundle,n);
    if (!mir || bundle->n < 2) return 0;
    size_t k = 2 + 2*le(bundle->p,2);
    const uint8_t *hints = take(bundle,k);
    if (!hints || !replay(code,r->size,mir,n,hints,k)) return 0;
    SHA256 sha;
    sha_init(&sha);
    sha_write(&sha,"BLREPLAY1",9);
    sha_write(&sha,t->isa.bytes,32);
    sha_write(&sha,header,14+r->name.n);
    sha_write(&sha,code_hash.bytes,32);
    sha_write(&sha,mir,n+k);
    Digest proof = sha_finish(&sha), ir = sha_bytes(mir,n);
    add(t,ir.bytes,32);
    add(t,proof.bytes,32);
    return 1;
}

/* BLPROOF1, u16 region count, then ordered records. Record headers:
   kind:u8, name length:u8, VA:u64, size:u32, printable name bytes.
   Function records append MIR (count:u8, return:u8, 11-byte operations)
   and replay data (count:u16 and byte pairs). All integers little-endian. */
const char *build(Trust *t, Slice elf, Slice bundle) {
    if (!elf.p || !executable(t,elf)) return "elf";
    if (!bundle.p || bundle.n > MAX_BUNDLE) return "bundle-size";
    Digest input = sha_bytes(bundle.p,bundle.n);
    const uint8_t *magic = take(&bundle,10);
    if (!magic || memcmp(magic,"BLPROOF1",8)) return "bundle-header";
    t->parts = le(magic+8,2);
    if (!t->parts || t->parts > MAX_PART) return "region-count";
    t->axioms = t->axiom_bytes = t->covered = 0;
    t->size = 0;
    t->isa = sha_bytes(model_start,(uintptr_t)model_end-(uintptr_t)model_start);
    t->elf = sha_bytes(elf.p,elf.n);
    uint64_t entry = le(elf.p+24,8);
    add(t,"BLTRUST1",8);
    add(t,t->isa.bytes,32);
    add(t,t->elf.bytes,32);
    add(t,input.bytes,32);
    put(t,entry,8);
    put(t,t->segments,2);
    put(t,t->parts,2);
    for (unsigned j = 0; j < t->segments; ++j) {
        Segment *s = t->rx+j;
        put(t,s->offset,8);
        put(t,s->va,8);
        put(t,s->size,8);
        add(t,s->sha.bytes,32);
    }
    unsigned seg = 0;
    uint64_t position = 0;
    int entered = 0;
    for (unsigned i = 0; i < t->parts; ++i) {
        const uint8_t *h = take(&bundle,14);
        if (!h || h[0] > PADDING || !h[1] || h[1] > 63) return "record-header";
        const uint8_t *name = take(&bundle,h[1]);
        if (!name) return "name";
        for (unsigned k = 0; k < h[1]; ++k)
            if (name[k] < 33 || name[k] > 126 || name[k] == '=') return "name";
        Region *r = &t->regions[i];
        *r = (Region){le(h+2,8),le(h+10,4),h[0],{name,h[1]}};
        if (seg == t->segments) return "extra-region";
        const Segment *s = t->rx+seg;
        if (r->va != s->va+position || !r->size || r->size > s->size-position)
            return "coverage";
        if (r->va == entry && (r->kind == START || r->kind == FUNCTION)) entered = 1;
        const uint8_t *code = elf.p+s->offset+position;
        Digest code_hash = sha_bytes(code,r->size);
        add(t,h,14+r->name.n);
        add(t,code_hash.bytes,32);
        if (r->kind == FUNCTION) {
            if (!function(t,h,r,code,code_hash,&bundle)) return "translation";
        } else {
            ++t->axioms;
            t->axiom_bytes += r->size;
        }
        position += r->size;
        t->covered += r->size;
        if (position == s->size) { ++seg; position = 0; }
    }
    if (bundle.n || seg != t->segments) return "incomplete-coverage";
    if (!entered) return "entry";
    if (t->size > MAX_SIDE) return "manifest-limit";
    t->root = sha_bytes(t->bytes,t->size);
    return NULL;
}

const char *verify(Trust *t, Slice elf, Slice bundle, Slice sidecar, const Digest *pin) {
    const char *why = build(t,elf,bundle);
    if (why) return why;
    if (!sidecar.p || sidecar.n != t->size || memcmp(t->bytes,sidecar.p,t->size)) return "manifest";
    if (pin && !same(*pin,t->root)) return "root";
    return NULL;
}
