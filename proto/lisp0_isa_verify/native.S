/* Execute exactly one statically assembled form. The harness chooses
   bounded arena addresses. Restore the host's forward string direction. */
.text
.globl native_step
native_step:
    mov %rdi, %r8
    mov %rsi, %r9
    mov 0(%r8), %rax
    mov 8(%r8), %rcx
    mov 16(%r8), %rdx
    mov 48(%r8), %rsi
    mov 56(%r8), %rdi
    pushq 136(%r8)
    popfq
    call *%r9
    pushfq
    popq 136(%r8)
    cld
    mov %rax, 0(%r8)
    mov %rcx, 8(%r8)
    mov %rdx, 16(%r8)
    mov %rsi, 48(%r8)
    mov %rdi, 56(%r8)
    ret

.globl scan, compare, copy_bytes, copy_words, copy_one, put_byte, fill_words
.globl clear_c, set_c, sign_extend, mark_bit, clear_bit
scan:        repne scasb; ret
compare:     repe cmpsb; ret
copy_bytes:  rep movsb; ret
copy_words:  rep movsq; ret
copy_one:    movsq; ret
put_byte:    stosb; ret
fill_words:  rep stosq; ret
clear_c:     clc; ret
set_c:       stc; ret
sign_extend: cqo; ret
mark_bit:    btsq $63, -1(%rax); ret
clear_bit:   btrq $63, -1(%rax); ret
.section .note.GNU-stack,"",@progbits
