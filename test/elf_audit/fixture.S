/* Standalone programs return the native stack high-water mark, not a
   verifier-supplied constant. R14 records entry SP; R15 samples the leaf. */
.section .data
secret_word: .quad 1, 3, 5
.section .text
.global _start
_start:
    mov %rsp, %r14
    lea -8(%rsp), %r15
    call subject
    sub %r15, %r14
    mov %r14d, %edi
    mov $60, %eax
    syscall

#ifndef SELECT
subject:
#if defined(FRAME)
    push %rbp
    mov %rsp, %rbp
    sub $160, %rsp
    mov %rsp, %r15
    mov %rdi, 8(%rsp)
    mov 8(%rsp), %rax
    leave
#elif defined(DEEP)
    sub $2048, %rsp
    mov %rsp, %r15
    add $2048, %rsp
#elif defined(NESTED)
    push %rbx
    sub $24, %rsp
    call middle
    add $24, %rsp
    pop %rbx
    ret
middle:
    push %r12
    call leaf
    pop %r12
    ret
leaf:
    lea -32(%rsp), %rsp
    mov %rsp, %r15
    lea 32(%rsp), %rsp
#elif defined(PATHS)
    test %rsi, %rsi
    jne 1f
    sub $40, %rsp
    mov %rsp, %r15
    add $40, %rsp
1:
#elif defined(CLEAR)
    xor %edi, %edi
    test %edi, %edi
    jne 1f
    push $25
    mov %rsp, %r15
    pop %rax
1:
#elif defined(PUBLIC_MEM)
    mov secret_word+8(%rip), %rax
    test %rax, %rax
    jne 1f
    mov %rax, %rsi
1:
#elif defined(PUBLIC_INDIRECT)
    mov $leaf, %eax
    call *%rax
    ret
leaf:
    mov %rsp, %r15
#elif defined(PUBLIC_DIV)
    mov $55, %eax
    xor %edx, %edx
    mov $5, %ecx
    div %ecx
#elif defined(DATA_FLOW)
    test %rdi, %rdi
    setne %al
    movzbl %al, %eax
    imul %rdi, %rax
    and $31, %eax
#elif defined(SECRET_MEM)
    mov secret_word(%rip), %rax
    test %rax, %rax
    jne 1f
    xor %eax, %eax
1:
#elif defined(OVERLAP)
    mov secret_word+7(%rip), %eax
    test %eax, %eax
    jne 1f
    nop
1:
#elif defined(SPILL)
    sub $16, %rsp
    mov %rdi, 8(%rsp)
    xor %edi, %edi
    mov 8(%rsp), %rcx
    test %rcx, %rcx
    je 1f
    nop
1:  mov %rsp, %r15
    add $16, %rsp
#elif defined(SPILL_CLEAR) || defined(SPILL_PARTIAL)
    push %rdi
    mov %rsp, %r15
#ifdef SPILL_CLEAR
    movq $0, (%rsp)
#else
    movl $0, (%rsp)  /* Upper half still belongs to the original argument. */
#endif
    pop %rcx
    test %rcx, %rcx
    jne 1f
    nop
1:
#elif defined(REGISTER_CLEAR) || defined(REGISTER_PARTIAL)
    xor %eax, %eax
#ifdef REGISTER_CLEAR
    mov %eax, %edi   /* Unlike a dword spill, this clears the upper half. */
#else
    sete %dil
#endif
    test %rdi, %rdi
    jne 1f
    nop
1:
#elif defined(SET_BRANCH)
    test %rdi, %rdi
    setne %al
    movzbl %al, %eax
    test %eax, %eax
    jne 1f
    nop
1:
#elif defined(TAKEN_BRANCH)
    test %rsi, %rsi
    jne 1f
    ret
1:  test %rdi, %rdi
    je 2f
    nop
2:
#elif defined(CMOV_ADDRESS)
    xor %ecx, %ecx
    mov $1, %eax
    test %rdi, %rdi
    cmovne %eax, %ecx
    mov secret_word+8(,%rcx,8), %eax
#elif defined(DIVIDEND_HIGH)
    mov %edi, %edx
    and $1, %edx
    xor %eax, %eax
    mov $5, %ecx
    div %ecx
#elif defined(CROSS_CALL)
    call leaf
    test %rax, %rax
    jne 1f
    nop
1:  ret
leaf:
    mov %rsp, %r15
    mov %rdi, %rax
#elif defined(ADDRESS)
    and $1, %edi
    mov secret_word+8(,%rdi,8), %rax
#elif defined(BASE_ADDRESS)
    and $1, %edi
    lea secret_word+8(,%rdi,8), %rax
    mov (%rax), %edx
#elif defined(INDIRECT_CALL) || defined(INDIRECT_JMP)
    mov $one, %eax
    mov $two, %ecx
    test %rdi, %rdi
    cmovne %rcx, %rax
#ifdef INDIRECT_CALL
    call *%rax
#else
    jmp *%rax
#endif
    ret
one: mov %rsp, %r15
    ret
two: mov %rsp, %r15
#elif defined(DIVISOR)
    or $1, %edi
    xor %edx, %edx
    mov $8, %eax
    div %edi
#elif defined(DIVIDEND)
    mov %edi, %eax
    cdq
    mov $3, %ecx
    idiv %ecx
#elif defined(CARRY)
    cmp %rdi, %rsi
    inc %rcx
    jb 1f
    nop
1:
#elif defined(BRANCH_FAR)
    test %edi, %edi
    je 1f
    .rept 160
    nop
    .endr
1:
#elif defined(DYNAMIC)
    sub %rdi, %rsp
    add %rdi, %rsp
#elif defined(CYCLE)
    call subject
#elif defined(MUTUAL)
    call middle
    ret
middle:
    call subject
#elif defined(INVALID_POP)
    pop %rax
#elif defined(UNBALANCED_PATH)
    test %esi, %esi
    jne 1f
    push %rbx
1:
#elif defined(RETURN_WRITE)
    mov %rdi, (%rsp)
#elif defined(LOOP)
    jmp subject
#elif defined(UNMODELED)
    ud2
#elif defined(INEXACT_PATH)
    xor %eax, %eax
    cmp $7, %eax
    jne 1f
    push %rbx
    pop %rbx
1:
#elif defined(BENCH)
    sub $16, %rsp
    mov %rsp, %r15
    .rept 2048
    mov %rdi, (%rsp)
    mov (%rsp), %rcx
    add $3, %rcx
    xor %rax, %rcx
    test %rcx, %rcx
    cmovne %rsi, %rax
    .endr
    add $16, %rsp
#else
#error Unknown fixture
#endif
    ret
#endif
.section .note.GNU-stack,"",@progbits
