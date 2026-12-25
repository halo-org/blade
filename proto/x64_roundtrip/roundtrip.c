#include "decode.h"
#include "simd.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

_Static_assert(offsetof(Cpu,rip) == 128 && offsetof(Cpu,rflags) == 136 &&
               offsetof(Cpu,ymm) == 144 && offsetof(Cpu,mxcsr) == 656,
               "T23 native.S layout");
Cpu initial, actual;
extern uint8_t arena[2*PAGE], snapshot[];
extern void run_native(void);
static X86 vm;
static uint8_t memory[2*PAGE], pages[2];
static unsigned sequence, coverage[OP_COUNT];

#include "generate.h"

static _Noreturn void fail(const Stream *s, const char *error)
{
    fprintf(stderr, "sequence=%u %s:", sequence, error);
    for (unsigned j = 0; j < s->code.n; ++j) fprintf(stderr," %02x",s->bytes[j]);
    fputc(10, stderr);
    exit(1);
}

static int equal(Arg want, Arg got, unsigned bits)
{
    if (want.kind != got.kind) return 0;
    uint64_t mask = UINT64_MAX;
    if (want.kind == IMM && bits && bits < 64) mask >>= 64 - bits;
    return !((want.value ^ got.value) & mask);
}

static const char *request_error(const Intent *i)
{
    Decode d;
    if (x86_decode(&vm,&d) != STEP) return "decode";
    if (d.length != i->end - i->start || d.op != i->op) return "opcode or length";
    if (i->bits && i->bits != d.bits) return "scalar width";
    if (i->source_bits && i->source_bits != d.src_bits) return "extension width";
    if (i->vl && (i->vl != 8*d.vector_bytes || i->left != d.vvvv)) return "VEX";
    if ((i->op == CMOVCC || i->op == SETCC || i->op == JCC) && d.cc != i->cc)
        return "condition";
    if (i->factors != d.factors || !equal(number(i->extra),number(d.extra),i->bits))
        return "multiplier";
    Arg src = i->target ? number(initial.rip + i->target->pos) : i->src;
    if (!equal(i->dst,d.dst,i->bits) || !equal(src,d.src,i->bits)) return "operands";
    return NULL;
}

/* Check that encoder intent is independently enforced even if a machine
   and a decoder could agree perfectly on the wrong bytes. Never execute
   these deliberately altered encodings on hardware. */
static void reject_mutations(void)
{
    Stream s = {0};
    s.code = x_init(s.bytes,sizeof s.bytes,s.fix,COUNT(s.fix));
    vm.cpu.gpr[R13] = 100;
    vm.cpu.gpr[R12] = 3;
    alu(&s,X_ADD,64,R9,xs(R13,R12,4,127),address(239),0);
    constant(&s,X_MOV,32,xip(&s.end,-200),address((uintptr_t)snapshot-200),121);
    vector(&s,256,XV_PADDD,VPADDD,12,10,xr(11),reg(11));
    x_bind(&s.code,&s.end);
    if (!x_link(&s.code)) abort();
    initial.rip = (uintptr_t)snapshot - s.code.n;
    uint8_t *code = memory + sizeof memory - s.code.n;
    memcpy(code,s.bytes,s.code.n);
    for (unsigned j = 0; j < s.count; ++j) {
        vm.cpu.rip = initial.rip + s.plan[j].start;
        if (request_error(&s.plan[j])) fail(&s,"mutation baseline");
    }
    static const struct {unsigned which, byte, change;} flips[] = {
        {0,0,1}, {0,0,2}, {0,0,4}, {0,0,8}, /* REX.B/X/R/W */
        {0,3,64}, {0,4,1},                  /* SIB scale and disp8 */
        {1,2,1}, {1,6,1},                   /* RIP displacement and imm32 */
        {2,2,8}, {2,2,4}                    /* VEX.vvvv and L */
    };
    for (unsigned j = 0; j < COUNT(flips); ++j) {
        const Intent *i = &s.plan[flips[j].which];
        if (flips[j].byte >= i->end-i->start) abort();
        vm.cpu.rip = initial.rip + i->start;
        uint8_t *p = code + i->start + flips[j].byte;
        *p ^= flips[j].change;
        if (!request_error(i)) fail(&s,"missed wrong operand");
        *p ^= flips[j].change;
    }
    printf("negative_encodings_rejected=%zu\n",COUNT(flips));
}


static void compare_cpu(const Stream *s)
{
    Cpu *model = &vm.cpu;
    for (int i = 0; i < 16; ++i) {
        if (model->gpr[i] != actual.gpr[i]) {
            fprintf(stderr,"r%d model=%lx cpu=%lx\n",i,model->gpr[i],actual.gpr[i]);
            fail(s,"register");
        }
        if (memcmp(&model->ymm[i], &actual.ymm[i], sizeof(Vector))) fail(s,"vector");
    }
    if (actual.rip != model->rip) fail(s,"rip");
    if (actual.mxcsr != model->mxcsr) fail(s,"mxcsr");
    if ((actual.rflags ^ model->rflags) & ~(uint64_t)(STATUS & ~vm.defined)) {
        fprintf(stderr,"flags model=%lx cpu=%lx defined=%x\n",
                model->rflags,actual.rflags,vm.defined);
        fail(s,"flags");
    }
    if (memcmp(memory,arena,sizeof memory)) fail(s,"data or code page");
}

static void verify(const Stream *s)
{
    if (mprotect(arena+PAGE,PAGE,PROT_READ|PROT_WRITE)) abort();
    memcpy(arena + sizeof memory - s->code.n,s->bytes,s->code.n);
    if (mprotect(arena+PAGE,PAGE,PROT_READ|PROT_EXEC)) abort();
    memcpy(memory,arena,sizeof memory);
    vm.cpu = initial;
    vm.defined = STATUS;
    unsigned visited = 0;
    for (unsigned step = 0; step < s->count; ++step) {
        uint64_t offset = vm.cpu.rip - initial.rip;
        unsigned j = 0;
        while (j < s->count && offset != s->plan[j].start) ++j;
        if (j == s->count || (visited & (1u<<j))) fail(s,"control flow");
        visited |= 1u << j;
        const char *error = request_error(&s->plan[j]);
        if (error) fail(s,error);
        enum X86Op op;
        if (x86_step(&vm,&op) != STEP || op != s->plan[j].op) fail(s,"model step");
        ++coverage[op];
    }
    if (vm.cpu.rip != (uintptr_t)snapshot) fail(s,"incorrect exit");
    run_native();
    compare_cpu(s);
}

static double now(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC,&ts)) abort();
    return (double)ts.tv_sec + ts.tv_nsec * 1e-9;
}

static void run(unsigned count)
{
    uintptr_t start = (uintptr_t)arena;
    if (start + sizeof memory != (uintptr_t)snapshot || start % PAGE ||
        start + sizeof memory > INT32_MAX) abort(); /* -no-pie for absolute disp32 */
    if (mmap(arena,sizeof memory,PROT_READ|PROT_WRITE,
             MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED,-1,0) != arena) abort();
    if (!x86_init(&vm,start,sizeof memory,memory,pages,start)) abort();
    pages[0] = READ | WRITE;
    pages[1] = READ | EXEC;
    reject_mutations();
    uint64_t ops = 0;
    unsigned verified = 0;
    double t = now();
    for (sequence = 0; sequence < count; ++sequence) {
        Stream stream;
        randomize();
        generate(&stream,sequence);
        verify(&stream);
        ops += stream.count;
        ++verified;
    }
    double elapsed = now() - t;
    for (unsigned i = 0; i < OP_COUNT; ++i) if (!coverage[i]) {
        fprintf(stderr,"missing family %u\n",i);
        exit(1);
    }
    printf("sequences_verified=%u instructions_verified=%lu families=%u final_mismatches=%u\n",
           verified,ops,OP_COUNT,count-verified);
    printf("seconds=%.6f triple_verify_kops_s=%.3f\n",elapsed,ops*0.001/elapsed);
}

int main(int argc, char **argv)
{
    unsigned count = argc == 2 ? strtoul(argv[1],NULL,0) : 131072;
    if (count < 100000 || !__builtin_cpu_supports("avx2")) return 1;
    pid_t child = fork();
    if (!child) {
        run(count);
        return 0;
    }
    int status;
    if (child < 0 || waitpid(child,&status,0) < 0) return 1;
    if (WIFSIGNALED(status)) fprintf(stderr,"signal %d\n",WTERMSIG(status));
    return !WIFEXITED(status) || WEXITSTATUS(status);
}
