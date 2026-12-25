#ifndef BLADE_ELF64_LINK_H
#define BLADE_ELF64_LINK_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

enum Section { TEXT, RODATA, DATA, BSS };
/* PC-relative fields are based at the end of the 4-byte displacement.
   REL32 requires a code target, RIP32 accepts any symbol. ABS64 writes
   the target address plus addend. Sites must be sorted and disjoint. */
enum Kind { REL32, RIP32, ABS64 };
typedef struct {
    enum Kind kind;
    uint32_t offset;
    const char *target;
    int64_t addend;
} Reloc;

/* Each symbol owns its section fragment. A null byte pointer is required
   for BSS. Local symbols shadow exports in the defining module only. */
typedef struct {
    const char *name;
    enum Section section;
    bool local;
    uint32_t align, length;
    const uint8_t *bytes;
    const Reloc *relocs;
    uint32_t count;
} Symbol;
typedef struct { const Symbol *symbols; size_t count; } Module;

enum LinkError {
    OK, TOO_MANY, BAD_SYMBOL, DUPLICATE, NO_ENTRY, UNDEFINED,
    BAD_RELOC, OUT_OF_RANGE, NO_SPACE
};
enum { MAX_SYMBOLS = 4096 };
typedef struct {
    const Symbol *def;
    uint64_t address, file_offset; /* address 0: dead, UINT64_MAX offset: BSS */
    int module;
    bool live;
} Placement;
typedef struct {
    size_t size, count, live;
    uint64_t input_bytes, dead_bytes, dead_bss;
    Placement map[MAX_SYMBOLS]; /* flattened input order */
} Layout;

/* On OK, image[0..layout->size) is the complete Linux executable.
   Inputs, image and layout must not alias; ignore outputs on error. */
enum LinkError link_elf(const Module *modules, size_t n, uint8_t *image,
                        size_t capacity, Layout *layout);

#endif
