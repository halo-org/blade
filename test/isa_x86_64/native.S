/* Called only in the differential test child. Save host ABI state, then
   transfer all guest state without leaving a reserved scratch register. */
.bss
.balign 8
host_rsp: .quad 0
host_mxcsr: .long 0

.text
.global run_native
.type run_native,@function
run_native:
    push %rbx
    push %rbp
    push %r12
    push %r13
    push %r14
    push %r15
    mov %rsp, host_rsp(%rip)
    stmxcsr host_mxcsr(%rip)
    ldmxcsr initial+656(%rip)
    cmpl $0, native_avx(%rip)
    je .Lload_sse
    .irp n,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15
        vmovdqu initial+144+32*\n(%rip), %ymm\n
    .endr
    jmp .Lload_done
.Lload_sse:
    .irp n,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15
        movdqu initial+144+32*\n(%rip), %xmm\n
    .endr
.Lload_done:
    pushq initial+136(%rip)
    popfq
    .set offset, 0
    .irp r,rax,rcx,rdx,rbx,rsp,rbp,rsi,rdi,r8,r9,r10,r11,r12,r13,r14,r15
        mov initial+offset(%rip), %\r
        .set offset, offset+8
    .endr
    jmp *initial+128(%rip)
.size run_native,.-run_native

/* Reserved pages are replaced by anonymous mmap, RW for data and RX for
   code. Every generated sequence falls through to exactly this boundary. */
.balign 4096
.global arena
arena:
    .space 8192
.global snapshot
snapshot:
    .set offset, 0
    .irp r,rax,rcx,rdx,rbx,rsp,rbp,rsi,rdi,r8,r9,r10,r11,r12,r13,r14,r15
        mov %\r, actual+offset(%rip)
        .set offset, offset+8
    .endr
    lea snapshot(%rip), %rax
    mov %rax, actual+128(%rip)
    mov host_rsp(%rip), %rsp
    pushfq
    popq actual+136(%rip)
    cmpl $0, native_avx(%rip)
    je .Lsave_sse
    .irp n,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15
        vmovdqu %ymm\n, actual+144+32*\n(%rip)
    .endr
    vzeroupper
    jmp .Lsave_done
.Lsave_sse:
    .irp n,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15
        movdqu %xmm\n, actual+144+32*\n(%rip)
    .endr
.Lsave_done:
    stmxcsr actual+656(%rip)
    ldmxcsr host_mxcsr(%rip)
    pop %r15
    pop %r14
    pop %r13
    pop %r12
    pop %rbp
    pop %rbx
    ret
.section .note.GNU-stack,"",@progbits
