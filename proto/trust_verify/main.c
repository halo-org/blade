#include "trust.h"

/* Freestanding Linux x86-64. Test builds use libc's memory primitives
   but exercise the same system calls, parser, proof and manifest code. */
#ifndef HOSTED
void *memcpy(void *p, const void *q, size_t n) {
    for (size_t i = 0; i < n; ++i) ((uint8_t *)p)[i] = ((const uint8_t *)q)[i];
    return p;
}
void *memset(void *p, int c, size_t n) {
    for (size_t i = 0; i < n; ++i) ((uint8_t *)p)[i] = c;
    return p;
}
int memcmp(const void *p, const void *q, size_t n) {
    const uint8_t *a = p, *b = q;
    for (size_t i = 0; i < n; ++i) if (a[i] != b[i]) return a[i]-b[i];
    return 0;
}
#endif

static long sys(long nr, long a, long b, long c) {
    long result;
    __asm__ volatile("syscall" : "=a"(result) : "a"(nr),"D"(a),"S"(b),"d"(c)
                     : "memory","rcx","r11");
    return result;
}
static int send(long fd, const uint8_t *data, size_t n) {
    while (n) {
        long k = sys(1,fd,(long)data,n);
        if (k == -4) continue;
        if (k <= 0) return 0;
        data += k;
        n -= k;
    }
    return 1;
}
/* All input buffers have one extra byte for overflow detection. */
static size_t read_file(const char *path, uint8_t *buf, size_t limit) {
    long fd = sys(2,(long)path,0,0);
    if (fd < 0) return 0;
    size_t used = 0;
    while (used <= limit) {
        long k = sys(0,fd,(long)(buf+used),limit+1-used);
        if (k == -4) continue;
        if (k < 0) { used = 0; break; }
        if (k == 0) break;
        used += k;
    }
    sys(3,fd,0,0);
    return used <= limit ? used : 0;
}
static uint8_t logbuf[4096];
static unsigned logged;
static int flush(void) {
    if (!send(1,logbuf,logged)) return 0;
    logged = 0;
    return 1;
}
static void put(uint8_t c) {
    if (logged < sizeof logbuf || flush()) logbuf[logged++] = c;
}
static void text(const char *s) { while (*s) put(*s++); }
static void decimal(const char *key, uint64_t n) {
    char rev[20];
    unsigned k = 0;
    text(key);
    do { rev[k++] = '0'+n%10; n /= 10; } while (n);
    while (k) put(rev[--k]);
}
static void hash(Digest d) {
    const char *digits = "0123456789abcdef";
    for (unsigned j = 0; j < 32; ++j) {
        put(digits[d.bytes[j]>>4]);
        put(digits[d.bytes[j]&15]);
    }
}
static int reject(const char *reason) {
    text("rejected "); text(reason); put(10);
    flush();
    return 1;
}
static int equal(const char *a, const char *b) {
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}
static int read_pin(const char *s, Digest *pin) {
    for (int i = 0; i < 64; ++i) {
        int d = s[i] >= '0' && s[i] <= '9' ? s[i]-'0' :
                s[i] >= 'a' && s[i] <= 'f' ? s[i]-'a'+10 : -1;
        if (d < 0) return 0;
        if (i&1) pin->bytes[i/2] |= d;
        else pin->bytes[i/2] = d<<4;
    }
    return !s[64];
}
static void summary(const Trust *t, const char *mode) {
    static const char *const names[] = {"verified","start","linux","ffi","inline","mmio","header","padding"};
    unsigned checked = t->covered - t->axiom_bytes;
    uint64_t share = (uint64_t)checked * 10000 / t->covered;
    text("trust="); text(mode); text(" root_sha256="); hash(t->root); put(10);
    text("isa_sha256="); hash(t->isa); text(" elf_sha256="); hash(t->elf); put(10);
    decimal("axiom_count=",t->axioms); decimal(" axiom_bytes=",t->axiom_bytes);
    decimal(" verified_functions=",t->parts-t->axioms);
    decimal(" verified_bytes=",checked); decimal(" rx_bytes=",t->covered);
    decimal(" verified_pct=",share/100); put('.'); put('0'+share/10%10); put('0'+share%10);
    decimal(" manifest_bytes=",t->size); put(10);
    for (unsigned i = 0; i < t->segments; ++i) {
        const Segment *s = &t->rx[i];
        decimal("rx va=",s->va); decimal(" offset=",s->offset); decimal(" bytes=",s->size);
        text(" sha256="); hash(s->sha); put(10);
    }
    for (unsigned i = 0; i < t->parts; ++i) {
        const Region *r = &t->regions[i];
        if (r->kind == FUNCTION) continue;
        text("axiom class="); text(names[r->kind]);
        decimal(" va=",r->va); decimal(" bytes=",r->size); text(" name=");
        for (size_t j = 0; j < r->name.n; ++j) put(r->name.p[j]);
        put(10);
    }
}
static uint8_t image[MAX_ELF+1], proofs[MAX_BUNDLE+1], side[MAX_SIDE+1];
static Trust audit;

/* make ELF SIDECAR BUNDLE creates a new explicit trust decision. check
   accepts either a trusted sidecar or a separately pinned SHA-256 root. */
int main(int argc, char **argv) {
    int create = argc == 5 && equal(argv[1],"make");
    if (!create && !((argc == 5 || argc == 6) && equal(argv[1],"check")))
        return reject("usage: trust_verify make|check ELF SIDECAR BUNDLE [ROOT_SHA256]");
    Digest pin;
    if (argc == 6 && !read_pin(argv[5],&pin)) return reject("invalid-root");
    Slice elf = {image,read_file(argv[2],image,MAX_ELF)};
    Slice bundle = {proofs,read_file(argv[4],proofs,MAX_BUNDLE)};
    if (create) {
        const char *why = build(&audit,elf,bundle);
        if (why) return reject(why);
        long fd = sys(2,(long)argv[3],1|64|128,0600); /* O_EXCL */
        if (fd < 0) return reject("create");
        int ok = send(fd,audit.bytes,audit.size);
        if (sys(3,fd,0,0) < 0 || !ok) return reject("write");
    } else {
        Slice manifest = {side,read_file(argv[3],side,MAX_SIDE)};
        const char *why = verify(&audit,elf,bundle,manifest,argc == 6 ? &pin : NULL);
        if (why) return reject(why);
    }
    summary(&audit,create ? "created" : argc == 6 ? "pinned" : "sidecar");
    return !flush();
}

#ifndef HOSTED
__asm__(".text; .globl _start; _start: mov (%rsp),%rdi; lea 8(%rsp),%rsi; call run");
_Noreturn void run(int argc, char **argv) {
    int status = main(argc,argv);
    sys(60,status,0,0);
    __builtin_unreachable();
}
#endif
