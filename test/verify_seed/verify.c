/* Concrete trace checks, not a claim for arbitrary inputs. The same input
 * bytes feed a native process and the closed x86/Linux transition system. */
#define _GNU_SOURCE
#include "x86.h"
#include <elf.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

#define REQUIRE(c) do { if (!(c)) { \
    fprintf(stderr, "%s:%d: %s failed\n", __FILE__, __LINE__, #c); exit(1); \
} } while (0)

typedef struct { size_t n; uint8_t data[CAPACITY]; } Blob;
static Blob hex_source, asm_source, fib_source, hex_image, asm_image, native_out;

static void read_file(Blob *b, const char *path)
{
    FILE *f = fopen(path, "rb");
    REQUIRE(f);
    b->n = fread(b->data, 1, sizeof b->data, f);
    REQUIRE(b->n && fgetc(f) == EOF && !ferror(f));
    REQUIRE(!fclose(f));
}

/* Independent decoder for the two annotated binary inputs. */
static void decode(Blob *image, const Blob *src)
{
    int comment = 0, high = -1;
    image->n = 0;
    for (size_t i = 0; i < src->n; ++i) {
        unsigned c = src->data[i];
        if (c == '#' || c == ';') comment = 1;
        if (c == '\r' || c == '\n') comment = 0;
        if (comment || c == ' ' || (c >= 9 && c <= 13)) continue;
        int d = c - '0' < 10 ? (int)c - '0' : (int)(c | 32) - 'a' + 10;
        REQUIRE((c - '0' < 10 || (c | 32) - 'a' < 6) && d >= 0 && d < 16);
        if (high < 0) high = d;
        else { image->data[image->n++] = (uint8_t)(16 * high + d); high = -1; }
    }
    REQUIRE(high == -1);
}

static int fd_from(const Blob *b)
{
    int fd = memfd_create("seed", MFD_CLOEXEC);
    REQUIRE(fd >= 3);
    if (b) {
        REQUIRE(write(fd, b->data, b->n) == (ssize_t)b->n);
        REQUIRE(lseek(fd, 0, SEEK_SET) == 0);
    }
    return fd;
}

static void native(const Blob *image, const Blob *input)
{
    int exe = fd_from(image), in = fd_from(input), out = fd_from(NULL);
    pid_t pid = fork();
    REQUIRE(pid >= 0);
    if (!pid) {
        char *args[] = {"seed", NULL}, *env[] = {NULL};
        if (dup2(in, 0) != 0 || dup2(out, 1) != 1) _exit(126);
        fexecve(exe, args, env);
        _exit(127);
    }
    int status;
    REQUIRE(waitpid(pid, &status, 0) == pid && WIFEXITED(status) && !WEXITSTATUS(status));
    REQUIRE(lseek(in, 0, SEEK_CUR) == (off_t)input->n);
    off_t n = lseek(out, 0, SEEK_END);
    REQUIRE(n > 0 && n <= CAPACITY);
    REQUIRE(pread(out, native_out.data, (size_t)n, 0) == n);
    native_out.n = (size_t)n;
    REQUIRE(!close(in) && !close(out) && !close(exe));
}

enum { BASE = 0x400000, ENTRY = BASE + 120, SCRATCH = 0x800000,
       SCRATCH_END = 0xf00000, TOP = 0x1000000, STACK = 5 * PAGE };
static X86 vm;
static uint8_t mem[TOP - BASE], pages[sizeof mem / PAGE], initialized[STACK];
static uint64_t image_end, lowest;
static int mapped;

static int inside(uint64_t a, size_t n, uint64_t lo, uint64_t hi)
{
    return a >= lo && a < hi && n <= hi - a;
}

/* Refine page permissions to byte bounds. The entry stack contains no
 * readable values: every byte consumed there must have been written. */
static int allowed(uint64_t a, size_t n, unsigned access)
{
    if (access & EXEC) return inside(a,n,ENTRY,image_end);
    if (inside(a,n,BASE,image_end)) return !(access & WRITE);
    if (mapped && inside(a,n,SCRATCH,SCRATCH_END)) return 1;
    if (!inside(a,n,TOP-STACK,TOP)) return 0;
    uint8_t *valid = initialized + (a - (TOP-STACK));
    if ((access & READ) && memchr(valid, 0, n)) return 0;
    if (access & WRITE) memset(valid, 1, n);
    if (a < lowest) lowest = a;
    return 1;
}

static void load(const Blob *image, const Blob *input)
{
    Elf64_Ehdr header;
    Elf64_Phdr ph;
    REQUIRE(image->n >= sizeof header + sizeof ph && image->n <= PAGE);
    memcpy(&header, image->data, sizeof header);
    REQUIRE(!memcmp(header.e_ident, ELFMAG, SELFMAG) && header.e_type == ET_EXEC);
    REQUIRE(header.e_ident[EI_CLASS] == ELFCLASS64 && header.e_ident[EI_DATA] == ELFDATA2LSB);
    REQUIRE(header.e_machine == EM_X86_64 && header.e_entry == ENTRY);
    REQUIRE(header.e_phoff == sizeof header && header.e_phnum == 1 && header.e_phentsize == sizeof ph);
    memcpy(&ph, image->data + header.e_phoff, sizeof ph);
    REQUIRE(ph.p_type == PT_LOAD && ph.p_flags == (PF_R|PF_X) && !ph.p_offset);
    REQUIRE(ph.p_vaddr == BASE && ph.p_filesz == image->n && ph.p_memsz == image->n);
    REQUIRE(x86_init(&vm, BASE, sizeof mem, mem, pages, BASE + PAGE));
    pages[0] = MAPPED|READ|EXEC;
    memset(pages + sizeof pages - STACK/PAGE, MAPPED|READ|WRITE, STACK/PAGE);
    memset(initialized, 0, sizeof initialized);
    memcpy(mem, image->data, image->n);
    image_end = BASE + image->n;
    lowest = TOP;
    mapped = 0;
    vm.allow = allowed;
    vm.cpu.rip = header.e_entry;
    vm.cpu.gpr[RSP] = TOP;
    memcpy(vm.os.files[0].bytes, input->data, input->n);
    vm.os.files[0].size = input->n;
}

static void verify(const char *label, const Blob *image, const Blob *input, const Blob *expected)
{
    native(image, input);
    if (expected) {
        REQUIRE(expected->n == native_out.n);
        REQUIRE(!memcmp(expected->data, native_out.data, expected->n));
    }
    load(image, input);
    uint64_t *r = vm.cpu.gpr, min_sp = TOP;
    unsigned steps = 0;
    for (;;) {
        REQUIRE(++steps < 10000000);
        uint64_t pc = vm.cpu.rip, nr = r[RAX], fd = r[RDI], count = r[RDX];
        uint64_t buffer = r[RSI], remaining = input->n - vm.os.fds[0].offset;
        enum X86Op op;
        enum X86Result status = x86_step(&vm, &op);
        if (status != STEP && status != HALT) {
            fprintf(stderr, "%s step %u: pc=%#" PRIx64 " fault=%d\n",label,steps,pc,status);
            exit(1);
        }
        REQUIRE(!vm.undefined_reads);
        REQUIRE(r[RSP] <= TOP && r[RSP] >= TOP-STACK);
        if (r[RSP] < min_sp) min_sp = r[RSP];
        if (op == SYSCALL) {
            if (nr == 0 || nr == 1) {
                /* Check the whole requested range, including reads at EOF. */
                REQUIRE(mapped ? inside(buffer,count,SCRATCH,SCRATCH_END)
                               : inside(buffer,count,TOP-16384,TOP));
                if (nr == 0) REQUIRE(fd == 0 && r[RAX] == (remaining < count ? remaining : count));
                else REQUIRE(fd == 1 && r[RAX] == count);
            } else if (nr == 9) {
                REQUIRE(!mapped && image == &asm_image && r[RAX] == SCRATCH);
                REQUIRE(r[RSI] == SCRATCH_END-SCRATCH && count == (READ|WRITE));
                mapped = 1;
            } else REQUIRE(nr == 60 && status == HALT);
        }
        if (status == HALT) break;
    }
    REQUIRE(vm.os.exited && !vm.os.status && !vm.os.files[2].size);
    REQUIRE(vm.os.fds[0].offset == input->n && mapped == (image == &asm_image));
    REQUIRE(vm.os.files[1].size == native_out.n);
    REQUIRE(!memcmp(vm.os.files[1].bytes, native_out.data, native_out.n));
    REQUIRE(!memcmp(mem, image->data, image->n));
    REQUIRE(lowest == min_sp);
    REQUIRE(TOP-min_sp == (image == &hex_image ? 16384+8 : 32));
    printf("%s_model_steps=%u %s_max_stack_bytes=%" PRIu64 " output_bytes=%zu\n",
           label, steps, label, TOP-min_sp, native_out.n);
}

int main(void)
{
    read_file(&hex_source,"../../seed/hex0.hex");
    read_file(&asm_source,"../../seed/asm0.hex");
    read_file(&fib_source,"../fixtures/fib.asm");
    decode(&hex_image, &hex_source);
    decode(&asm_image, &asm_source);
    verify("hex0", &hex_image, &hex_source, &hex_image);
    verify("hex0_build_asm0", &hex_image, &asm_source, &asm_image);
    verify("asm0", &asm_image, &fib_source, NULL);
    puts("bit_exact_vs_linux=1 undefined_flag_reads=0");
    return 0;
}
