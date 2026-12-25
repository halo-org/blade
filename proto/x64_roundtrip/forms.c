/* This regression probe also builds against the original T23 public API.
   Compare the same encoder requests with make forms.bin ISA=... . */
#include "x86.h"
#include "simd.h"
#include <stdio.h>

static X86 vm;
static uint8_t mem[PAGE], perm[1];
static unsigned gaps, tested;

static void check(XCode *c, const char *name)
{
    vm.cpu = (Cpu){.gpr={[RBP]=128}, .mxcsr=0x1f80};
    vm.defined = STATUS;
    ++tested;
    if (c->error || x86_step(&vm,NULL) != STEP || vm.cpu.rip != c->n) {
        fprintf(stderr, "unsupported form: %s\n", name);
        ++gaps;
    }
    c->n = 0;
}

int main(void)
{
    if (!x86_init(&vm,0,PAGE,mem,perm,0)) return 2;
    perm[0] = READ | EXEC;
    XCode c = x_init(mem,PAGE,NULL,0);
    x_unary(&c,X_INC,8,xr(1)); check(&c,"inc");
    x_unary(&c,X_DEC,64,xr(12)); check(&c,"dec");
    x_alu(&c,X_XCHG,32,1,xr(11),0); check(&c,"xchg");
    x_shift(&c,X_RCL,16,xr(5),5); check(&c,"rcl");
    x_shift(&c,X_RCR,32,xr(9),X_CL); check(&c,"rcr");
    static const struct {enum XSimple op; const char *name;} simple[] = {
        {X_CLC,"clc"}, {X_STC,"stc"}, {X_CBW,"cbw"}, {X_CWDE,"cwde"},
        {X_CDQE,"cdqe"}, {X_CWD,"cwd"}, {X_CDQ,"cdq"}, {X_CQO,"cqo"},
        {X_LEAVE,"leave"}, {X_VZEROUPPER,"vzeroupper"}
    };
    for (unsigned i = 0; i < sizeof simple / sizeof *simple; ++i) {
        x_simple(&c,simple[i].op);
        check(&c,simple[i].name);
    }
    printf("probed_forms=%u unsupported_forms=%u\n",tested,gaps);
    return !!gaps;
}
