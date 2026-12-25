# Runtime objects: header followed by count Lisp values, or count bytes
# plus a NUL for syscall paths. count is bounded by HEAP before tagging.
words:
    mov rcx, rax
    shr rcx, 8
    cmp al, BYTES
    jne .Lword_count
    shr rcx, 3
    inc rcx
.Lword_count:
    inc rcx
    ret

# Allocate a header in rax and reserve its payload. Allocation safepoints
# have no live mobile pointers in registers: operands remain on the VM
# value stack until allocation completes. Preserve rbx and rbp.
alloc:
    call words
    lea rdx, [r12+rcx*8]
    cmp rdx, [limit]
    jbe .Lfits
    push rax
    call collect
    pop rax
    call words
    lea rdx, [r12+rcx*8]
    cmp rdx, [limit]
    ja oom
.Lfits:
    mov [r12], rax
    lea rax, [r12+1]
    mov r12, rdx
    ret

# Cheney collection. A low bit in an old header marks a forwarding
# pointer. Static ASTs have no mutable pointer fields except globals.
collect:
    push rbx
    push rbp
    mov r12, [spare]
    mov ebx, offset values
.Lroots:
    cmp rbx, r13
    jae .Lglobals
    call forward
    add rbx, 8
    jmp .Lroots
.Lglobals:
    mov ebp, offset buckets
.Lbucket:
    mov rbx, [rbp]
.Lsymbol:
    test rbx, rbx
    jz .Lnext_bucket
    add rbx, PAY
    call forward
    mov rbx, [rbx+8]
    jmp .Lsymbol
.Lnext_bucket:
    add rbp, 8
    cmp rbp, offset buckets+2048
    jb .Lbucket
    mov rbx, [spare]
.Lscan_next:
    cmp rbx, r12
    jae .Lflip
    mov rax, [rbx]
    call words
    lea rbp, [rbx+rcx*8]
    cmp al, BYTES
    je .Lskip_payload
    add rbx, 8
.Lfields:
    cmp rbx, rbp
    jae .Lscan_next
    call forward
    add rbx, 8
    jmp .Lfields
.Lskip_payload:
    mov rbx, rbp
    jmp .Lscan_next
.Lflip:
    mov rax, [active]
    mov rcx, [spare]
    mov [active], rcx
    mov [spare], rax
    add rcx, HEAP
    mov [limit], rcx
    pop rbp
    pop rbx
    ret

forward:
    mov rsi, [rbx]
    test sil, 1
    jz .Lstatic
    cmp rsi, [active]
    jb .Lstatic
    cmp rsi, [limit]
    jae .Lstatic
    dec rsi
    mov rax, [rsi]
    test al, 1
    jnz .Lforwarded
    call words
    mov rdi, r12
    mov rdx, rsi
    rep movsq
    lea rax, [r12+1]
    mov [rdx], rax
    mov r12, rdi
.Lforwarded:
    mov [rbx], rax
.Lstatic:
    ret
