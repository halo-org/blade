xor rdi, rdi
:exit_rel8 mov rax, 60 syscall
:check_rel8 movb rcx, [rax] cmp rcx, rbx jne bad_rel8
movb rcx, [rax+1] shl rcx, 56 sar rcx, 56
add rax, 2 add rax, rcx cmp rax, rdx je valid_rel8
:bad_rel8 mov rdi, 2 mov rdx, r8 mov rax, 1 syscall
mov rdi, 1 jmp exit_rel8
:valid_rel8 ret
