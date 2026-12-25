#include "resolver.h"
#include <elf.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>

// x86-64 Linux: edi is the unary input, eax the accumulator and result.
// Each const32 use is interned by (module, declaration, literal). Full and
// live differ only in the roots. Release additionally inlines small callees.
typedef enum { FULL, LIVE, RELEASE } Mode;
enum { INSTANCES = 2048, RELOCS = 32768, CAP = 2 << 20, INLINE_WORK = 128 };
typedef struct { const Module *m; int fn; uint32_t k; int start; } Instance;
typedef struct { int at, target; } Reloc;
typedef struct {
    const World *world;
    Mode mode;
    int count, patches, size, inlined;
    Instance items[INSTANCES];
    Reloc reloc[RELOCS];
    unsigned char code[CAP];
} Image;

static void emit(Image *im, const void *data, int n) {
    if (n > CAP - im->size) fail("machine code limit");
    memcpy(im->code + im->size, data, n);
    im->size += n;
}
#define BYTES(im, ...) emit(im, (unsigned char[]){__VA_ARGS__}, sizeof((unsigned char[]){__VA_ARGS__}))

static int intern(Image *im, Instance x) {
    for (int i = 0; i < im->count; ++i) {
        Instance y = im->items[i];
        if (x.m == y.m && x.fn == y.fn && x.k == y.k) return i;
    }
    if (im->count == INSTANCES) fail("specialization limit");
    im->items[im->count] = x;
    return im->count++;
}

static void call(Image *im, int index) {
    if (im->patches == RELOCS) fail("relocation limit");
    BYTES(im, 0xe8);
    im->reloc[im->patches++] = (Reloc){im->size, index};
    BYTES(im, 0, 0, 0, 0);
}

static void lower(Image *im, Instance x) {
    const Body *b = x.m->body[x.fn];
    for (int j = 0; j < b->count; ++j) {
        const ModuleOp *op = &b->ops[j];
        if (op->op == MOD_CALL || op->op == APPLY) {
            const Module *m = lookup(im->world, op->module);
            int fn = find_fn(&m->local, op->name);
            if (fn < 0) fail("missing verified callee");
            Instance next = {m, fn, op->value, 0};
            if (im->mode == RELEASE && m->local.fns[fn].work <= INLINE_WORK) {
                ++im->inlined;
                lower(im, next);
            } else {
                BYTES(im, 0x89, 0xc7); // mov edi,eax
                call(im, intern(im, next));
            }
        } else {
            uint32_t word = op->op == ADDK ? x.k : op->value;
            if (op->op == MOD_MUL) BYTES(im, 0x69, 0xc0); // imul eax,eax,k
            else BYTES(im, 0x05);                    // add eax,k
            emit(im, &word, 4);
        }
    }
}

// Read one little-endian word from stdin, call root, write one word.
static void entry(Image *im) {
    BYTES(im, 0x48,0x83,0xec,8, 0x31,0xc0, 0x31,0xff, 0x48,0x89,0xe6,
          0xba,4,0,0,0, 0x0f,5, 0x83,0xf8,4, 0x75,0);
    int short_read = im->size - 1;
    BYTES(im, 0x8b,0x3c,0x24);
    call(im, 0);
    BYTES(im, 0x89,4,0x24, 0xb8,1,0,0,0, 0x89,0xc7, 0x48,0x89,0xe6,
          0xba,4,0,0,0, 0x0f,5);
    im->code[short_read] = (unsigned char)(im->size - short_read - 1);
    BYTES(im, 0x31,0xff, 0x83,0xf8,4, 0x40,0x0f,0x95,0xc7, 0xb8,60,0,0,0, 0x0f,5);
}

static Image *build(const World *w, const char *root, Mode mode) {
    for (int i = 0; i < w->count; ++i)
        if (!w->modules[i]->certificate) fail("missing proof for %s", w->modules[i]->local.name);
    Module *m = lookup(w, root);
    int fn = find_fn(&m->local, "run");
    if (find_fn(&m->api, "run") < 0 || m->local.fns[fn].generic) fail("need exported unary run");
    Image *im = calloc(1, sizeof *im);
    if (!im) fail("image allocation failed");
    im->world = w;
    im->mode = mode;
    intern(im, (Instance){m, fn, 0, 0});
    if (mode == FULL) {
        for (int i = 0; i < w->count; ++i) {
            Module *owner = w->modules[i];
            for (int j = 0; j < owner->local.nfns; ++j)
                if (!owner->local.fns[j].generic) intern(im, (Instance){owner, j, 0, 0});
        }
    }
    entry(im);
    // The worklist grows as calls discover new concrete instantiations.
    for (int i = 0; i < im->count; ++i) {
        im->items[i].start = im->size;
        BYTES(im, 0x89, 0xf8); // mov eax,edi
        lower(im, im->items[i]);
        BYTES(im, 0xc3);
    }
    for (int i = 0; i < im->patches; ++i) {
        Reloc r = im->reloc[i];
        int32_t rel = im->items[r.target].start - r.at - 4;
        memcpy(im->code + r.at, &rel, 4);
    }
    return im;
}

static void save(const Image *im, const char *path) {
    const size_t header = sizeof(Elf64_Ehdr) + sizeof(Elf64_Phdr);
    Elf64_Ehdr eh = {
        .e_ident = {ELFMAG0,ELFMAG1,ELFMAG2,ELFMAG3,ELFCLASS64,ELFDATA2LSB,EV_CURRENT},
        .e_type = ET_EXEC, .e_machine = EM_X86_64, .e_version = EV_CURRENT,
        .e_entry = 0x400000 + header, .e_phoff = sizeof eh, .e_ehsize = sizeof eh,
        .e_phentsize = sizeof(Elf64_Phdr), .e_phnum = 1,
    };
    Elf64_Phdr ph = {.p_type = PT_LOAD, .p_flags = PF_R|PF_X, .p_vaddr = 0x400000,
                     .p_filesz = header + im->size, .p_memsz = header + im->size, .p_align = 4096};
    FILE *out = fopen(path, "wb");
    if (!out || fwrite(&eh, sizeof eh, 1, out) != 1 || fwrite(&ph, sizeof ph, 1, out) != 1 ||
        fwrite(im->code, im->size, 1, out) != 1 || fclose(out) || chmod(path, 0755)) fail("ELF write failed");
    char side[4096];
    if (snprintf(side, sizeof side, "%s.trust", path) >= (int)sizeof side) fail("path too long");
    out = fopen(side, "wb");
    if (!out) fail("manifest open failed");
    trust_bundle(out, im->world);
    if (ferror(out) || fclose(out)) fail("manifest write failed");
    printf("code_bytes=%d elf_bytes=%zu instances=%d inlined=%d\n", im->size, ph.p_filesz,
           im->count, im->inlined);
    for (int i = 0; i < im->count; ++i) {
        Instance x = im->items[i];
        printf("%d %s.%s %u\n", x.start, x.m->api.name, x.m->local.fns[x.fn].name, x.k);
    }
}

static double now(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t)) fail("clock failed");
    return t.tv_sec * 1e9 + t.tv_nsec;
}

static double measure(const Image *im, int reps, uint32_t expected) {
    unsigned char *p = mmap(NULL, im->size, PROT_READ|PROT_WRITE, MAP_PRIVATE|MAP_ANONYMOUS, -1, 0);
    if (p == MAP_FAILED) fail("mmap failed");
    memcpy(p, im->code, im->size);
    if (mprotect(p, im->size, PROT_READ|PROT_EXEC)) fail("mprotect failed");
    unsigned char *entrypoint = p + im->items[0].start;
    uint32_t (*run)(uint32_t);
    _Static_assert(sizeof run == sizeof entrypoint, "x86-64 function pointer");
    memcpy(&run, &entrypoint, sizeof run);
    uint32_t x = 29;
    double start = now();
    for (int i = 0; i < reps; ++i) x = run(x);
    double elapsed = now() - start;
    if (x != expected) fail("native result differs from proved contract");
    if (munmap(p, im->size)) fail("munmap failed");
    return elapsed / reps;
}

static int compare(const void *a, const void *b) {
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

static void benchmark(World *w, const char *root, int n, char **paths) {
    enum { ROUNDS = 9, REPS = 50000, LOADS = 30 };
    double start = now();
    for (int i = 0; i < LOADS; ++i) {
        World sample;
        resolve(&sample, n, paths);
        dispose(&sample);
    }
    printf("resolve_%dmods_us=%.3f\n", w->count, (now() - start) / (1000 * LOADS));
    Image *all = build(w, root, FULL), *live = build(w, root, LIVE), *release = build(w, root, RELEASE);
    Instance entrypoint = all->items[0];
    Affine a = entrypoint.m->api.fns[find_fn(&entrypoint.m->api, "run")].post;
    uint32_t expected = 29;
    for (int i = 0; i < REPS; ++i) expected = a.x * expected + a.c;
    double before[ROUNDS], after[ROUNDS];
    for (int i = 0; i < ROUNDS; ++i) {
        if (i % 2) after[i] = measure(release, REPS, expected);
        before[i] = measure(live, REPS, expected);
        if (!(i % 2)) after[i] = measure(release, REPS, expected);
    }
    qsort(before, ROUNDS, sizeof(double), compare);
    qsort(after, ROUNDS, sizeof(double), compare);
    printf("full_bytes=%d live_bytes=%d release_bytes=%d dce_code_reduction_pct=%.3f\n",
           all->size, live->size, release->size, 100.0 * (all->size - live->size) / all->size);
    printf("live_ns=%.3f release_ns=%.3f inline_speedup_x=%.3f\n", before[ROUNDS/2], after[ROUNDS/2], before[ROUNDS/2]/after[ROUNDS/2]);
    free(all);
    free(live);
    free(release);
}

int main(int argc, char **argv) {
    World w;
    if (argc < 4) fail("usage: resolver verify DIR INPUT... | {full|live|release} ROOT ELF INPUT... | {bench|cross} ROOT INPUT...");
    if (!strcmp(argv[1], "cross")) {
        resolve(&w, argc - 3, argv + 3);
        check_wpo(&w, argv[2]);
    } else if (!strcmp(argv[1], "verify") || !strcmp(argv[1], "bench")) {
        resolve(&w, argc - 3, argv + 3);
        if (!strcmp(argv[1], "verify")) publish(&w, argv[2]);
        else benchmark(&w, argv[2], argc - 3, argv + 3);
    } else {
        Mode mode;
        if (!strcmp(argv[1], "full")) mode = FULL;
        else if (!strcmp(argv[1], "live")) mode = LIVE;
        else if (!strcmp(argv[1], "release")) mode = RELEASE;
        else fail("unknown mode");
        resolve(&w, argc - 4, argv + 4);
        Image *im = build(&w, argv[2], mode);
        save(im, argv[3]);
        free(im);
    }
    dispose(&w);
    return 0;
}
