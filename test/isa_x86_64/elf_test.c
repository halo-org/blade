#include <elf.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include "enc/elf64.h"
#include "model/x86.h"

uint32_t hello(XCode *), fib(XCode *), dot_sse2(XCode *), dot_avx2(XCode *);
uint32_t slice_near(XCode *), slice_short(XCode *);

/* Independent contract for these one-page x86-64 images, not a generic
   ELF loader. Use the host ABI fields, not offsets from the encoder. */
enum { BASE = 0x400000, HEAD = sizeof(Elf64_Ehdr) + sizeof(Elf64_Phdr) };
static int image(const uint8_t *buf, uint32_t n) {
    if (n <= HEAD || n > PAGE) return 0;
    const Elf64_Ehdr file = {
        .e_ident = {ELFMAG0, ELFMAG1, ELFMAG2, ELFMAG3, ELFCLASS64, ELFDATA2LSB, EV_CURRENT},
        .e_type = ET_EXEC, .e_machine = EM_X86_64, .e_version = EV_CURRENT,
        .e_entry = BASE + HEAD, .e_phoff = sizeof file, .e_ehsize = sizeof file,
        .e_phentsize = sizeof(Elf64_Phdr), .e_phnum = 1
    };
    const Elf64_Phdr segment = {
        .p_type = PT_LOAD, .p_flags = PF_R | PF_X, .p_vaddr = BASE, .p_paddr = BASE,
        .p_filesz = n, .p_memsz = n, .p_align = PAGE
    };
    return !memcmp(buf, &file, sizeof file) &&
           !memcmp(buf + sizeof file, &segment, sizeof segment);
}

static unsigned rejected, decoded;

/* Decode only bytes inside the file segment. The executable page also
   contains zero fill. A fetch beyond the file must not complete an opcode. */
static enum X86Result checked_step(X86 *x, const uint8_t *buf, uint32_t n) {
    uint64_t pc = x->cpu.rip - BASE;
    Instruction d, prefix;
    if (pc < HEAD || pc >= n || x86_decode(buf + pc, n - pc, &d) != STEP) abort();
    for (unsigned k = 0; k < d.length; ++k) {
        if (x86_decode(buf + pc, k, &prefix) != PAGE_FAULT) abort();
        ++rejected;
    }
    uint64_t next = x->cpu.rip + d.length;
    enum X86Op op = OP_COUNT;
    enum X86Result result = x86_step(x, &op);
    if (op != d.op) abort();
    if (d.relative) {
        if (x->cpu.rip != next + d.displacement && (op != JCC || x->cpu.rip != next)) abort();
    } else if (op != CALL && op != JMP && op != RET && x->cpu.rip != next) abort();
    ++decoded;
    return result;
}

static void controls(const uint8_t *buf, uint32_t n) {
    uint8_t bad[PAGE];
    if (!image(buf, n)) abort();
    for (uint32_t i = 0; i < n; ++i) {
        if (image(buf, i)) abort();
        ++rejected;
    }
    memcpy(bad, buf, n);
    for (unsigned i = 0; i < HEAD * 8; ++i) {
        bad[i / 8] ^= 1u << (i % 8);
        if (image(bad, n)) abort();
        bad[i / 8] ^= 1u << (i % 8);
        ++rejected;
    }
}

/* Model the exact emitted PT_LOAD and a separate writable stack, then
   compare Linux stdout and exit status to both this model and the oracle. */
static void simulate(const char *name, const uint8_t *buf, uint32_t n,
                     const char *expected, int status, unsigned jump) {
    static X86 x;
    uint8_t memory[2 * PAGE] = {0}, permissions[2];
    controls(buf, n);
    if (!x86_init(&x, BASE, sizeof memory, memory, permissions, BASE + PAGE)) abort();
    x.cpu.rip = BASE + HEAD;
    x.cpu.gpr[RSP] = BASE + sizeof memory;
    permissions[0] = READ | EXEC;
    permissions[1] = READ | WRITE;
    memcpy(memory, buf, n);
    if (jump) {
        /* A one-byte relocation error must miss the first instruction
           after the length and four dwords. Only the model sees it. */
        uint64_t target = BASE + HEAD + jump + 20;
        enum X86Op op;
        ++memory[HEAD + 1];
        if (x86_step(&x, &op) != STEP || op != JMP || x.cpu.rip != target + 1) abort();
        ++rejected;
        --memory[HEAD + 1];
        x.cpu.rip = BASE + HEAD;
        if (x86_step(&x, &op) != STEP || op != JMP || x.cpu.rip != target ||
            x86_step(&x, &op) != STEP || op != LEA || x.cpu.gpr[R13] != target - 16) abort();
    }
    for (unsigned i = 0; i < 10000; ++i) {
        enum X86Result result = checked_step(&x, buf, n);
        if (result == STEP) continue;
        const File *out = &x.os.files[1];
        if (result == HALT && x.os.exited && x.os.status == status &&
            out->size == strlen(expected) && !memcmp(out->bytes, expected, out->size)) return;
        fprintf(stderr, "%s: model result %d at %#llx, exit %d, stdout %u bytes\n",
                name, result, (unsigned long long)x.cpu.rip, x.os.status, out->size);
        exit(1);
    }
    fprintf(stderr, "%s: exceeded model step bound\n", name);
    exit(1);
}

static void check(const char *name, uint32_t (*gen)(XCode *), const char *expected, int status) {
    uint8_t buf[1024];
    memset(buf, 0xa5, sizeof buf);
    XFix fix[16];
    XCode c = x_elf_begin(buf, sizeof buf, fix, 16);
    uint32_t n = gen(&c);
    if (!n || c.error) { fprintf(stderr, "%s: encode error %d\n", name, c.error); exit(1); }
    simulate(name, buf, n, expected, status, gen == slice_short ? 2 : gen == slice_near ? 5 : 0);
    FILE *f = fopen(name, "wb");
    if (!f || fwrite(buf, 1, n, f) != n || fclose(f) || chmod(name, 0700)) {
        perror(name); exit(1);
    }
    int fd[2], result = 0;
    if (pipe(fd)) { perror("pipe"); exit(1); }
    pid_t pid = fork();
    if (pid < 0) { perror("fork"); exit(1); }
    if (!pid) {
        close(fd[0]);
        if (dup2(fd[1], 1) < 0) _exit(126);
        close(fd[1]);
        alarm(2);
        execl(name, name, (char *)0);
        _exit(127);
    }
    close(fd[1]);
    char actual[128];
    size_t len = 0;
    while (len < sizeof actual) {
        ssize_t k = read(fd[0], actual + len, sizeof actual - len);
        if (k < 0) { perror("read"); exit(1); }
        if (!k) break;
        len += k;
    }
    close(fd[0]);
    if (waitpid(pid, &result, 0) != pid || !WIFEXITED(result) || WEXITSTATUS(result) != status ||
        len != strlen(expected) || memcmp(actual, expected, len)) {
        fprintf(stderr, "%s: stdout size %zu, wait status %d\n", name, len, result); exit(1);
    }
    printf("%s: %u bytes, model+native stdout verified (%zu bytes), exit %d\n", name, n, len, status);
}
int main(void) {
    check("hello.elf", hello, "Hello, world!\n", 0);
    check("fib.elf", fib, "", 55);
    int expected = 0;
    for (int i = 1; i <= 8; ++i) expected += i * (9 - i);
    check("dot-sse2.elf", dot_sse2, "", expected);
    check("dot-avx2.elf", dot_avx2, "", expected);
    check("slice-near.elf", slice_near, "", 3);
    check("slice-short.elf", slice_short, "", 3);
    printf("elf_controls=%u elf_steps=%u\n", rejected, decoded);
}
