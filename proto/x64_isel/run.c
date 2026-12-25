#define _GNU_SOURCE
#include "elf64.h"
#include "kernels.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)
enum { CAP = 4096, COUNT = 256, SAMPLES = 9, INPUTS = 4096 };
typedef struct { uint8_t *page; Fn fn; int bytes; Stats stats; } Image;
typedef struct { Word x,y,z; } Input;
static Word sorted[COUNT], words[COUNT];
static uint64_t passed;

static Word random_word(void) {
    static Word s = 0x5234af;
    s ^= s << 13;
    s ^= s >> 7;
    s ^= s << 17;
    return s;
}
static Input input(int kernel, unsigned i, int bench) {
    Word x = random_word(), y = random_word(), z = random_word();
    if (!bench && i < 64) x = (UINT64_C(1) << i) - 1;
    if (kernel < SEARCH) return (Input){x,y,z};
    if (kernel == SEARCH) {
        x = (Word)sorted;
        z = i % 31 ? z % (COUNT/3+2) : UINT64_MAX;
    } else x = (Word)words;
    return (Input){x, bench ? COUNT : i % (COUNT+1), z};
}

static Image compile(const Mir *m, int opt) {
    XFix fix[64];
    Image image = {0};
    image.page = mmap(NULL, CAP, PROT_READ|PROT_WRITE, MAP_PRIVATE|MAP_ANONYMOUS, -1, 0);
    CHECK(image.page != MAP_FAILED);
    XCode x = x_init(image.page, CAP, fix, 64);
    CHECK(select_x64(&x, m, opt, &image.stats));
    image.bytes = x.n;
    CHECK(!mprotect(image.page, CAP, PROT_READ|PROT_EXEC));
    memcpy(&image.fn, &image.page, sizeof(image.fn));
    return image;
}
static void release(Image image) { CHECK(!munmap(image.page, CAP)); }

/* Produce standalone ELF64s whose startup code calls the kernel, checks
 * the entire 64-bit return value, then exits with its comparison status. */
static void elf(int kernel, int opt, Image image) {
    uint8_t data[CAP];
    XFix fix[64];
    XLabel entry = {0}, array = {0};
    XCode x = x_elf_begin(data, CAP, fix, 64);
    Input a = input(kernel, 93, 1);
    Word expected = reference[kernel](a.x, a.y, a.z);
    if (kernel >= SEARCH) x_lea(&x, 64, X_DI, xip(&array, 0));
    else x_imm(&x, X_MOV, 64, xr(X_DI), a.x);
    x_imm(&x, X_MOV, 64, xr(X_SI), a.y);
    x_imm(&x, X_MOV, 64, xr(X_DX), a.z);
    x_branch(&x, X_CALL, &entry, 0);
    x_imm(&x, X_MOV, 64, xr(X_CX), expected);
    x_alu(&x, X_CMP, 64, X_AX, xr(X_CX), 0);
    x_set(&x, X_NE, xr(X_DI));
    x_extend(&x, 0, 32, X_DI, 8, xr(X_DI));
    x_imm(&x, X_MOV, 32, xr(X_AX), 60);
    x_simple(&x, X_SYSCALL);
    if (kernel >= SEARCH) {
        x_bind(&x, &array);
        x_bytes(&x, (const void *)a.x, sizeof(words));
    }
    while (x.n % 16 && !x.error) x_simple(&x, X_NOP);
    x_bind(&x, &entry);
    CHECK(select_x64(&x, kernels+kernel, opt, NULL));
    CHECK(x_elf_finish(&x));
    CHECK(x.n-entry.pos == (unsigned)image.bytes);
    CHECK(!memcmp(data+entry.pos, image.page, image.bytes));
    char path[96];
    snprintf(path, sizeof path, "./%s-%s.elf", names[kernel], opt ? "isel" : "naive");
    FILE *out = fopen(path, "wb");
    CHECK(out && fwrite(data, 1, x.n, out) == x.n);
    CHECK(!fclose(out) && !chmod(path, 0755));
    pid_t child = fork();
    CHECK(child >= 0);
    if (!child) { execl(path, path, (char *)NULL); _exit(127); }
    int status;
    CHECK(waitpid(child, &status, 0) == child && WIFEXITED(status) && !WEXITSTATUS(status));
    passed++;
}

static void expect(Fn fn, Input a, Word expected) {
    Word got = fn(a.x, a.y, a.z);
    if (expected != got) {
        fprintf(stderr, "(%"PRIx64", %"PRIx64", %"PRIx64"): got %"PRIx64" expected %"PRIx64"\n",
                a.x, a.y, a.z, got, expected);
        exit(1);
    }
    passed++;
}
static void kernels_test(Image images[KERNELS][2]) {
    for (int k = 0; k < KERNELS; k++) {
        for (int mode = 0; mode < 2; mode++) elf(k, mode, images[k][mode]);
        for (int i = 0; i < INPUTS; i++) {
            Input a = input(k, i, 0);
            Word w = reference[k](a.x, a.y, a.z);
            if (k == SEARCH) {
                CHECK(w <= a.y);
                CHECK(!w || sorted[w-1] < a.z);
                CHECK(w == a.y || sorted[w] >= a.z);
            }
            for (int mode = 0; mode < 2; mode++) expect(images[k][mode].fn, a, w);
        }
    }
    CHECK(images[DIVMOD][1].stats.magic == 1 && images[DIVMOD][1].stats.fused == 1);
    CHECK(images[BITS][1].stats.zero_ext == 1);
    CHECK(images[CLAMP][1].stats.cmov == 2);
    CHECK(images[SEARCH][1].stats.compares == 1 && images[SEARCH][1].stats.leas == 2);
    Stats s = images[SUM][1].stats;
    CHECK(s.reductions && s.aligned && s.fused == 2 && s.tests == 1 && s.fallthrough == 2 && s.moves);
}

/* Check every vector-tail length against an inaccessible following page.
 * Also exercise a nonzero displacement and a countdown with no COPY. */
static void tails(Image images[KERNELS][2]) {
    uint8_t *memory = mmap(NULL, 8192, PROT_READ|PROT_WRITE, MAP_PRIVATE|MAP_ANONYMOUS, -1, 0);
    CHECK(memory != MAP_FAILED && !mprotect(memory+4096, 4096, PROT_NONE));
    Word *end = (Word *)(memory+4096);
    for (int i = 1; i <= COUNT; i++) end[-i] = random_word();
    Mir m = kernels[SUM];
    m.row[10].k = 8;
    /* Remove row 13 (copy) and renumber subsequent operands. */
    m.row[7].b--; m.row[8].b--; m.row[9].b--;
    for (int id = 13; id < m.n; id++) m.row[id] = m.row[id+1];
    m.n--; m.row[15].a--; m.row[16].b--; m.row[17].a--;
    m.block[1].end--; m.block[2].start--; m.block[2].end--;
    Image variant = compile(&m, 1);
    CHECK(variant.stats.reductions);
    for (int n = 0; n <= COUNT; n++) {
        Input a = {(Word)(end-n), n, random_word()};
        for (int k = CRC32C; k <= SUM; k++) {
            Word expected = reference[k](a.x,a.y,a.z);
            expect(images[k][1].fn, a, expected);
            if (k == SUM) expect(variant.fn, (Input){a.x-8,a.y,a.z}, expected);
        }
    }
    release(variant);
    CHECK(!munmap(memory, 8192));
}

static Word division(Op op, Word n, Word d) {
    if (op == UDIV) return n/d;
    if (op == UMOD) return n%d;
    /* MIR wraps MIN/-1. Never ask C to evaluate that undefined case. */
    if (d == UINT64_MAX) return op == SDIV ? -n : 0;
    int64_t a = (int64_t)n, b = (int64_t)d;
    return (Word)(op == SDIV ? a/b : a%b);
}
static void divisions(void) {
    Mir m = {.n=3, .nb=1, .block={{1,3,0}}, .row={
        [1]={.op=ARG,.reg=X_DI}, [2]={.reg=X_AX,.a=1}, [3]={.op=RETURN,.a=2}}};
    Word top = UINT64_C(1) << 63;
    for (int j = 0; j < 512; j++) {
        Word base = UINT64_C(1) << (j % 64);
        Word d = j < 192 ? base + (j/64)-1 : j < 384 ? -(base+(j/64)-4) : random_word();
        if (!d) d = 10;
        for (Op op = UDIV; op <= SMOD; op++) {
            m.row[2].op = op;
            m.row[2].k = (int64_t)d;
            for (int mode = 0; mode < 2; mode++) {
                Image img = compile(&m, mode);
                Word v[] = {0, 1, -1, d, d-1, d+1, -d, -d-1, -d+1, top, top-1, top+1,
                            UINT64_MAX/d*d, top/d*d, top/d*d-1, top/d*d+1};
                for (unsigned i = 0; i < 256; i++) {
                    Word n = i < sizeof(v)/sizeof(*v) ? v[i] : random_word();
                    expect(img.fn, (Input){n,d,op}, division(op,n,d));
                }
                release(img);
            }
        }
    }
}

static void idioms(void) {
    Mir m = {.n=5, .nb=1, .block={{1,5,0}}, .row={
        [1]={.op=ARG,.reg=X_DI}, [2]={.op=ARG,.reg=X_SI}, [3]={.op=ARG,.reg=X_DX},
        [5]={.op=RETURN,.a=4}}};
    Row rows[] = {
        {.op=BOOL,.reg=X_AX,.a=1,.b=2,.cc=X_B}, {.op=MASK,.reg=X_AX,.a=1,.b=2},
        {.op=CARRY,.reg=X_DX,.a=1,.b=2,.c=3}, {.op=Z32,.reg=X_DI,.a=1},
        {.op=MULI,.reg=X_AX,.a=1,.k=3}, {.op=MULI,.reg=X_DI,.a=1,.k=5},
        {.op=MULI,.reg=X_AX,.a=1,.k=9}, {.op=ADDR,.reg=X_AX,.a=1,.b=2,.scale=8,.k=-19},
        {.op=SEL,.reg=X_DI,.a=1,.b=2,.c=1,.d=3,.cc=X_B}
    };
    for (unsigned i = 0; i < sizeof rows/sizeof *rows; i++) {
        m.row[4] = rows[i];
        for (int mode = 0; mode < 2; mode++) {
            Image f = compile(&m, mode);
            if (mode && i == 0) CHECK(f.stats.setcc);
            if (mode && i == 1) CHECK(f.stats.sbb);
            if (mode && i == 2) CHECK(f.stats.adc);
            if (mode && i >= 4 && i <= 7) CHECK(f.stats.leas);
            for (int j = 0; j < 1024; j++) {
                Word a = random_word(), b = j % 8 ? random_word() : a, c = random_word();
                Word w[] = {a<b, -(Word)(a<b), c+(a<b), (uint32_t)a, a*3, a*5, a*9,
                            a+b*8-19, a<b ? a : c};
                expect(f.fn, (Input){a,b,c}, w[i]);
            }
            release(f);
        }
    }
}

static void bounds(void) {
    uint8_t data[CAP];
    XFix fix[64];
    XCode x = x_init(data, 1, fix, 64);
    CHECK(!select_x64(&x, kernels, 1, NULL) && x.error == X_FULL);
    Mir m = kernels[DIVMOD];
    m.row[2].k = 0;
    x = x_init(data, CAP, fix, 64);
    CHECK(!select_x64(&x, &m, 1, NULL) && x.error == X_BAD);
    m = kernels[SUM];
    m.row[7].reg = X_CX;
    x = x_init(data, CAP, fix, 64);
    CHECK(!select_x64(&x, &m, 1, NULL) && x.error == X_BAD);
    m = kernels[CLAMP];
    m.row[4].c = 255;
    x = x_init(data, CAP, fix, 64);
    CHECK(!select_x64(&x, &m, 1, NULL) && x.error == X_BAD);

    /* Deliberately cold block first in MIR; a long hot trace forces
     * rel32 replay after branch inversion and fallthrough layout. */
    m = (Mir){.n=65,.nb=3,.block={{1,2,0},{3,4,0},{5,65,0}},.row={
        [1]={.op=ARG,.reg=X_DI}, [2]={.op=NZ,.a=1,.yes=2,.no=1,.likely=1},
        [3]={.op=LIT,.reg=X_AX,.k=42}, [4]={.op=RETURN,.a=3},
        [5]={.op=COPY,.reg=X_AX,.a=1}, [65]={.op=RETURN,.a=64}}};
    for (int i = 6; i <= 64; i++) m.row[i] = (Row){.op=ADDI,.reg=X_AX,.a=i-1,.k=1};
    Image f = compile(&m, 1);
    CHECK(f.stats.fallthrough == 1 && f.bytes > 127);
    expect(f.fn, (Input){0}, 42);
    expect(f.fn, (Input){.x=7}, 66);
    release(f);
}

static volatile Word sink;
static uint64_t clock_ns(void) {
    struct timespec t;
    CHECK(clock_gettime(CLOCK_MONOTONIC_RAW, &t) == 0);
    return (Word)t.tv_sec * UINT64_C(1000000000) + t.tv_nsec;
}
static double time_fn(Fn f, const Input *inputs, unsigned rounds) {
    Word sum = 0;
    uint64_t start = clock_ns();
    for (unsigned i = 0; i < rounds; i++) {
        const Input *a = inputs + (i & (INPUTS-1));
        sum += f(a->x, a->y, a->z);
    }
    uint64_t elapsed = clock_ns()-start;
    sink = sum;
    return (double)elapsed / rounds;
}
static double median(double *samples) {
    for (int i = 1; i < SAMPLES; i++) {
        double v = samples[i];
        int j = i;
        while (j && samples[j-1] > v) { samples[j] = samples[j-1]; j--; }
        samples[j] = v;
    }
    return samples[SAMPLES/2];
}
static void benchmark(Image images[KERNELS][2]) {
    Input args[INPUTS];
    int bytes[2] = {0};
    double speedup = 0, ratio = 0;
    printf("kernel naive_B isel_B naive_ns isel_ns gcc_ns speedup isel_over_gcc\n");
    for (int k = 0; k < KERNELS; k++) {
        Fn f[] = {images[k][0].fn, images[k][1].fn, reference[k]};
        unsigned rounds = k < SEARCH ? 2000000 : 100000;
        for (int i = 0; i < INPUTS; i++) args[i] = input(k,i,1);
        double ns[3][SAMPLES];
        for (int mode = 0; mode < 3; mode++) time_fn(f[mode], args, INPUTS);
        for (int i = 0; i < SAMPLES; i++) {
            Word result = 0;
            for (int j = 0; j < 3; j++) {
                int mode = (i+j) % 3;
                ns[mode][i] = time_fn(f[mode], args, rounds);
                if (j) CHECK(result == sink);
                result = sink;
            }
        }
        double base = median(ns[0]), opt = median(ns[1]), gcc = median(ns[2]);
        printf("%s %d %d %.4f %.4f %.4f %.4f %.4f\n", names[k], images[k][0].bytes,
               images[k][1].bytes, base, opt, gcc, base/opt, opt/gcc);
        for (int j = 0; j < 2; j++) bytes[j] += images[k][j].bytes;
        speedup += base/opt;
        ratio += opt/gcc;
    }
    printf("avg_speedup_vs_naive_codegen=%.4f ratio_vs_gcc_o3=%.4f bytes_saved_pct=%.4f\n",
           speedup/KERNELS, ratio/KERNELS, 100.0*(bytes[0]-bytes[1])/bytes[0]);
}

int main(int argc, char **argv) {
    CHECK(argc == 2 && (!strcmp(argv[1], "test") || !strcmp(argv[1], "bench")));
    for (unsigned i = 0; i < COUNT; i++) { words[i] = random_word(); sorted[i] = i/3; }
    Image images[KERNELS][2];
    for (int k = 0; k < KERNELS; k++)
        for (int mode = 0; mode < 2; mode++) images[k][mode] = compile(kernels+k, mode);
    kernels_test(images);
    tails(images);
    divisions();
    idioms();
    bounds();
    printf("oracle_tests_passed=%"PRIu64" (including 12 standalone ELF64 executions)\n", passed);
    if (!strcmp(argv[1], "bench")) benchmark(images);
    for (int k = 0; k < KERNELS; k++)
        for (int mode = 0; mode < 2; mode++) release(images[k][mode]);
    return 0;
}
