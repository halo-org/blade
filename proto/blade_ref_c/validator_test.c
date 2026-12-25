/* Feed deliberately mismatched MIR and machine code through the real gates. */
#include "ir.h"
#include "elf64.h"
#include <setjmp.h>
#include <stdlib.h>
#include <stdio.h>

static jmp_buf trap;
static const char *expected_error;
static uint8_t image[IMAGE_MAX];
Observation expected[INPUTS];
unsigned witness;
int domain = 1, cells;
uint64_t stack_limit = STACK_MAX, helper_limit = STACK_MAX;

_Noreturn void reject(int node, const char *reason, uint64_t left, uint64_t right) {
    (void)node; (void)left; (void)right;
    if (!expected_error || strcmp(reason, expected_error)) abort();
    longjmp(trap, 1);
}

static void machine_test(void) {
    uint8_t body[32];
    XCode c = x_init(body, sizeof body, NULL, 0);
    x_imm(&c, X_MOV, 32, xr(X_AX), 42);
    x_simple(&c, X_RET);
    size_t n = pack_elf(image, body, c.n);
    expected[0].result = 42;
    validate_elf(image, n);
    image[n - c.n + 1] ^= 1;
    expected_error = "tval.return";
    if (!setjmp(trap)) { validate_elf(image, n); abort(); }
    expected_error = NULL;
}

static void symbolic_test(void) {
    Fn f = {.n = 3, .nb = 1, .ins = {
        [1] = {.op = ARG}, [2] = {ADD, {1, 1}, 0}, [3] = {RET, {2}, 0}
    }};
    uint8_t code[32];
    XCode c = x_init(code, sizeof code, NULL, 0);
    x_alu(&c, X_MOV, 64, X_AX, xr(X_DI), 0);
    x_alu(&c, X_ADD, 64, X_AX, xr(X_DI), 0);
    x_simple(&c, X_RET);
    symbolic(&f, code, c.n);
    if (!symbol_bytes) abort();
    f.ins[2].op = SUB;
    expected_error = "tval.symbolic";
    if (!setjmp(trap)) { symbolic(&f, code, c.n); abort(); }
}

int main(void) {
    machine_test();
    symbolic_test();
    puts("translation_mutations_blocked=2");
}
