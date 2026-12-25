# Native integer mask selection and a private spill across a direct call.
.text
.globl nf_select, nf_begin, nf_leaf, nf_end
.type nf_select, @function
nf_select:
nf_begin:
    push %rbp
    mov %rsp,%rbp
    sub $16,%rsp
    mov %rdi,-8(%rbp)
    call nf_leaf
    mov -8(%rbp),%rsi
    xor %rsi,%rax
    leave
    ret
.size nf_select, .-nf_select
.type nf_leaf, @function
.hidden nf_leaf
nf_leaf:
    push %rbp
    mov %rsp,%rbp
    sub $32,%rsp
    mov %rsi,%rax
    and %rdi,%rax
    leave
    ret
nf_end:
.size nf_leaf, .-nf_leaf
.section .note.GNU-stack,"",@progbits
