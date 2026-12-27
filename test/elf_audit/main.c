#include "manifest.h"
#include "native.h"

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
static const char *suffix(const char *s, const char *prefix) {
    while (*prefix) if (*s++ != *prefix++) return NULL;
    return s;
}
static int registers(const char *s, Policy *p) {
    static const char *const names[] = {"rax","rcx","rdx","rbx","rsp","rbp","rsi","rdi",
                                        "r8","r9","r10","r11","r12","r13","r14","r15"};
    for (;;) {
        const char *rest = NULL;
        unsigned i;
        for (i = 0; i < 16; ++i) {
            rest = suffix(s,names[i]);
            if (rest && (!*rest || *rest == ',')) break;
        }
        if (i == 16 || i == SP || (p->secret & (1<<i))) return 0;
        p->secret |= 1<<i;
        if (!*rest) return 1;
        s = rest+1;
    }
}
static int integer(const char **str, uint64_t *out) {
    const char *s = *str;
    unsigned base = suffix(s,"0x") ? 16 : 10;
    if (base == 16) s += 2;
    const char *begin = s;
    uint64_t n = 0;
    while (*s && *s != ':') {
        unsigned d = *s >= '0' && *s <= '9' ? *s-'0' : *s >= 'a' && *s <= 'f' ? *s-'a'+10 : 16;
        if (d >= base || n > (UINT64_MAX-d)/base) return 0;
        n = base*n+d;
        ++s;
    }
    *out = n;
    *str = s;
    return s != begin;
}

static Image image;
static Manifest manifest;
static uint8_t bytes[MAX_FILE+1], expected[MAX_MANIFEST+1];

static void report(Proof out, const char *trust) {
    static const char *const kind[] = {"axiom-data","verified","axiom-seed"};
    text("accepted ct=public trust="); text(trust);
    decimal(" stack_bytes=",out.peak);
    decimal(" rx_segments=",image.count);
    decimal(" verified_bytes=",manifest.checked);
    decimal(" axiom_bytes=",manifest.assumed);
    text(" file_sha256="); hash(image.hash); put(10);
    for (unsigned i = 0; i < image.count; ++i) {
        const Segment *s = image.rx+i;
        decimal("rx offset=",s->off); decimal(" va=",s->va); decimal(" size=",s->size);
        text(" sha256="); hash(s->hash); put(10);
        for (size_t a = s->off; a < s->off+s->size;) {
            size_t b = run_end(&image,a,s->off+s->size);
            decimal("range begin=",a); decimal(" end=",b);
            text(" kind="); text(kind[image.mark[a]]); put(10);
            a = b;
        }
    }
}

static int native_report(void) {
    Native out;
    if (!audit_native(&image,&out)) {
        decimal("offset=",out.pc); put(' ');
        return reject("native-structure");
    }
    text("accepted native structural-only");
    decimal(" frames=",out.frames); decimal(" instructions=",out.instructions);
    decimal(" calls=",out.calls); decimal(" branches=",out.branches);
    decimal(" compact=",out.compact); decimal(" stack_ceiling=",out.peak);
    put(10);
    return !flush();
}

int main(int argc, char **argv) {
    static const char *const errors[] = {"valid","elf","policy","unsupported","outside-text",
        "dynamic-stack","unbalanced","recursion","back-edge","unknown-target","store","limit","inexact"};
    static const char *const leaks[] = {"public","secret-branch","secret-indirect","secret-address","secret-div"};
    Policy policy = {0};
    Region regions[16];
    policy.regions = regions;
    const char *baseline = NULL, *emit = NULL;
    if (argc < 2) return reject("usage: elf_audit file --native | file [--secrets=rdi,rsi] "
                                "[--memory=address:size] [--emit=file|--manifest=file]");
    const char *mode = argc == 3 ? suffix(argv[2],"--native") : NULL;
    int native = mode && !*mode;
    for (int i = native ? argc : 2; i < argc; ++i) {
        const char *p;
        if ((p = suffix(argv[i],"--secrets="))) {
            if (!registers(p,&policy)) return reject("registers");
        } else if ((p = suffix(argv[i],"--memory="))) {
            uint64_t lo, n;
            if (policy.count == 16 || !integer(&p,&lo) || *p++ != ':' ||
                !integer(&p,&n) || *p || !n || n > UINT64_MAX-lo) return reject("memory");
            regions[policy.count++] = (Region){lo,lo+n};
        } else if (!baseline && !emit && (p = suffix(argv[i],"--manifest="))) baseline = p;
        else if (!baseline && !emit && (p = suffix(argv[i],"--emit="))) emit = p;
        else return reject("options");
    }
    size_t n = read_file(argv[1],bytes,MAX_FILE);
    if (!n || !parse(&image,bytes,n)) return reject("elf");
    if (native) return native_report();
    Proof out = verify(&image,&policy);
    if (!certified(out)) {
        decimal("pc=",out.leak ? out.leak_pc : out.error_pc); put(' ');
        return reject(out.leak ? leaks[out.leak] : errors[out.error]);
    }
    if (!record(&manifest,&image,&policy,out)) return reject("manifest-limit");
    if (baseline && (read_file(baseline,expected,MAX_MANIFEST) != manifest.used ||
                     memcmp(expected,manifest.bytes,manifest.used))) return reject("manifest-mismatch");
    if (emit) {
        long fd = sys(2,(long)emit,1|64|128,0600); /* O_EXCL: never overwrite a trust root */
        if (fd < 0) return reject("manifest-create");
        int ok = send(fd,manifest.bytes,manifest.used);
        if (sys(3,fd,0,0) < 0 || !ok) return reject("manifest-write");
    }
    report(out,baseline ? "matched" : emit ? "created" : "unbound");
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
