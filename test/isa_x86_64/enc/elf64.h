#ifndef BLADE_ELF64_H
#define BLADE_ELF64_H
#include "x64.h"

/* Reserve a single executable, read-only PT_LOAD. No section table, interpreter,
   linker, heap or libc. Entry is the first byte appended after x_elf_begin. */
enum { X_ELF_BASE = 0x400000, X_ELF_HEAD = 64 + 56 };
static inline XCode x_elf_begin(uint8_t *buf, uint32_t cap, XFix *fix, uint32_t count) {
    XCode c = x_init(buf, cap, fix, count);
    if (cap < X_ELF_HEAD) c.error = X_FULL;
    if (!c.error) c.n = X_ELF_HEAD;
    return c;
}
static inline int x_elf_finish(XCode *c) {
    if (!x_link(c)) return 0;
    if (c->n <= X_ELF_HEAD) { c->error = X_BAD; return 0; }
    uint8_t *p = c->data;
    x_le(p, 0x010102464c457f, 8);  /* ELF64, little-endian, System V */
    x_le(p + 8, 0, 8);
    x_le(p + 16, 0x1003e0002, 8); /* ET_EXEC, EM_X86_64, current version */
    x_le(p + 24, X_ELF_BASE + X_ELF_HEAD, 8);
    x_le(p + 32, 64, 8);
    x_le(p + 40, 0, 8);
    x_le(p + 48, 0x0038004000000000, 8);
    x_le(p + 56, 1, 8);
    x_le(p + 64, 0x500000001, 8); /* PT_LOAD, PF_R | PF_X */
    x_le(p + 72, 0, 8);
    x_le(p + 80, X_ELF_BASE, 8);
    x_le(p + 88, X_ELF_BASE, 8);
    x_le(p + 96, c->n, 8);
    x_le(p + 104, c->n, 8);
    x_le(p + 112, 4096, 8);
    return 1;
}
#endif
