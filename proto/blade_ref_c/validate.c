#include "common.h"
#include "x86.h"

/* Replay the actual linked bytes under the independent ISA model. Validate
   every legal input plus the ABI rejection edge. Only exit is permitted. */
enum { BASE = 0x400000, RAM = IMAGE_MAX + PAGE + STACK_MAX + PAGE };
static X86 vm;
static uint8_t memory[RAM], perms[RAM / PAGE];
unsigned machine_steps;

void validate_elf(const uint8_t *elf, size_t size) {
    uint64_t sp = BASE + RAM - 16;
    uint64_t workspace = sp - ((cells * 8 + 15) & ~15);
    memcpy(memory, elf, size);
    for (witness = 0; witness <= (unsigned)domain; witness++) {
        if (!x86_init(&vm, BASE, RAM, memory, perms, BASE+IMAGE_MAX))
            reject(0, "model.init", 0, 0);
        memset(perms, MAPPED | READ | EXEC, (size + PAGE - 1)/PAGE);
        memset(perms + (IMAGE_MAX + PAGE)/PAGE, MAPPED | READ | WRITE, STACK_MAX/PAGE + 1);
        memset(memory + workspace - BASE, 0, sp - workspace);
        uint64_t argc = witness + 1;
        memcpy(memory + sp - BASE, &argc, sizeof argc);
        vm.cpu.gpr[RSP] = sp;
        vm.cpu.rip = BASE + 120;
        unsigned limit = MAX_STEPS * 80, depth = 0;
        uint64_t child_sp = 0;
        while (limit--) {
            enum X86Op op;
            uint64_t pc = vm.cpu.rip;
            if (pc < BASE + 120 || pc >= BASE + size) reject(0, "tval.pc", pc, size);
            enum X86Result status = x86_step(&vm, &op);
            machine_steps++;
            if (sp - vm.cpu.gpr[RSP] > stack_limit)
                reject(0, "stack", sp - vm.cpu.gpr[RSP], stack_limit);
            /* Conservative for heterogeneous helper budgets: the whole
               nested subtree must fit the smallest helper declaration. */
            if (status == STEP && op == CALL && ++depth == 2)
                child_sp = vm.cpu.gpr[RSP] + 8;
            if (depth >= 2 && child_sp - vm.cpu.gpr[RSP] > helper_limit)
                reject(0, "helper.stack", child_sp - vm.cpu.gpr[RSP], helper_limit);
            if (status == STEP && op == RET && !depth--) reject(0, "tval.frame", 0, 0);
            if (status == HALT && vm.os.exited) break;
            if (status != STEP || op == SYSCALL) reject(0, "tval.decode", pc, status);
        }
        bool outside = witness == (unsigned)domain;
        uint64_t answer = outside ? 125 : expected[witness].result;
        if (depth || !vm.os.exited || vm.os.status != answer || vm.cpu.gpr[RDI] != answer)
            reject(0, "tval.return", vm.cpu.gpr[RDI], answer);
        if (!outside && memcmp(memory + workspace - BASE, expected[witness].words, cells * 8))
            reject(0, "tval.store", witness, cells);
    }
}
