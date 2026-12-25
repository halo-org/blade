.text
.globl _start
.type _start,@function
_start:
    xor %ebp, %ebp
    mov (%rsp), %rdi             # argc
    lea 8(%rsp), %rsi            # argv
    lea 8(%rsi,%rdi,8), %rdx     # skip argv[argc] == NULL
    and $-16, %rsp
    call blade_main
    mov %eax, %edi
    call rt_exit_group
.size _start, .-_start
.section .note.GNU-stack,"",@progbits
