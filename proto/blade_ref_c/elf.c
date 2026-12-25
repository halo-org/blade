#include "common.h"
#include "elf64.h"

size_t pack_elf(uint8_t *elf, const void *machine, size_t size) {
    XFix fixes[4];
    XCode c = x_elf_begin(elf, IMAGE_MAX, fixes, 4);
    XLabel entry = {0}, exit = {0};
    x_alu(&c, X_MOV, 64, X_DI, xm(X_SP, 0), 0); /* argc */
    x_imm(&c, X_SUB, 64, xr(X_DI), 1);
    x_imm(&c, X_CMP, 64, xr(X_DI), domain);
    x_imm(&c, X_MOV, 32, xr(X_AX), 125);
    x_branch(&c, X_AE, &exit, 0);
    x_imm(&c, X_SUB, 64, xr(X_SP), (cells * 8 + 15) & ~15);
    x_alu(&c, X_MOV, 64, X_SI, xr(X_SP), 0);
    x_branch(&c, X_CALL, &entry, 0);
    x_bind(&c, &exit);
    x_alu(&c, X_MOV, 64, X_DI, xr(X_AX), 0);
    x_imm(&c, X_MOV, 32, xr(X_AX), 60);
    x_simple(&c, X_SYSCALL);
    x_bind(&c, &entry);
    x_bytes(&c, machine, size);
    if (!x_elf_finish(&c)) reject(0, "elf.encoding", c.error, 0);
    return c.n;
}
