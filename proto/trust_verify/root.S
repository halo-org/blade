/* The trust root identifies the actual ISA replay rules compiled here. */
.section .rodata
.globl model_start, model_end
model_start:
    .incbin "model.h"
    .byte 0
    .incbin "model.c"
model_end:
.section .note.GNU-stack,"",@progbits
