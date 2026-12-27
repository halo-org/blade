mov rdi,0 mov rax,0 sub rax,1 inc rax
db 0x72 db 3 inc rdi
shl rax,0 db 0x74 db 3 inc rdi
dec rax db 0x72 db 3 inc rdi
mov rax,0x8000000000000000 shr rax,1
db 0x70 db 3 inc rdi
mov rax,0x7fffffffffffffff add rax,1
db 0x7d db 3 inc rdi
mov rax,60 syscall
