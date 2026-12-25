# Linux x86-64 only. Paths supplied by Lisp are bytevectors with a
# guaranteed trailing NUL. Reject embedded terminators before openat.
filename:
    unless_kind rdi, BYTES, type_error
    mov rcx, [rdi-1]
    shr rcx, 8
    jz io_error
    lea rsi, [rdi+PAY]
    mov rdi, rsi
    xor eax, eax
    repne scasb
    je io_error
    mov rdi, rsi
    ret

strlen:
    push rdi
    mov rcx, -1
    xor eax, eax
    repne scasb
    not rcx
    dec rcx
    pop rdi
    ret

open_path:
    mov rsi, rdi
    mov rdi, -100                    # AT_FDCWD
    mov r10d, 493                    # 0755 for new outputs
    mov eax, 257
    syscall
    test rax, rax
    js io_error
    mov rdi, rax
    ret
close_fd:
    mov eax, 3
    syscall
    test rax, rax
    js io_error
    ret

read_path:
    xor edx, edx
    call open_path
    mov esi, offset input
.Lread:
    mov edx, offset input+INPUT+1
    sub rdx, rsi
    jz full
    xor eax, eax
    syscall
    cmp rax, -4
    je .Lread
    test rax, rax
    js io_error
    jz .Leof
    add rsi, rax
    jmp .Lread
.Leof:
    call close_fd
    mov byte ptr [rsi], 0
    mov rcx, rsi
    sub rcx, offset input
    ret

do_read:
    mov rdi, [r13-8]
    call filename
    call read_path
    mov edi, offset input
    jmp .Lcopy_bytes
do_argv:
    mov rax, [r13-8]
    shr rax, 1
    jc type_error
    cmp rax, [argc]
    jae .Lno
    mov rdi, [args]
    mov rdi, [rdi+rax*8]
    call strlen
.Lcopy_bytes:
    mov rax, rcx
    shl rax, 8
    or rax, BYTES
    push rdi
    push rcx
    call alloc
    pop rcx
    pop rsi
    lea rdi, [rax+PAY]
    rep movsb
    mov byte ptr [rdi], 0
    jmp replace

do_write:
    mov rdi, [r13-16]
    call filename
    sub r13, 8
    mov r8, [r13]
    unless_kind r8, BYTES, type_error
    mov edx, 577                    # O_WRONLY | O_CREAT | O_TRUNC
    call open_path
    lea rsi, [r8+PAY]
    mov rdx, [r8-1]
    shr rdx, 8
    call write_all
    call close_fd
    mov eax, TRUE
    jmp replace

write_all:
    test rdx, rdx
    jz .Lwrote
.Lwrite:
    mov eax, 1
    syscall
    cmp rax, -4
    je .Lwrite
    test rax, rax
    jle io_error
    add rsi, rax
    sub rdx, rax
    jnz .Lwrite
.Lwrote:
    ret

.section .rodata
nil_text:  .ascii "()"
true_text: .ascii "#t"
false_text:.ascii "#f"
func_text: .ascii "#<procedure>"
cycle_text:.ascii "#<cycle>"
.text

char:
    push rax
    mov rsi, rsp
    mov edx, 1
    call stdout
    pop rax
    ret
stdout:
    mov edi, 1
    jmp write_all

do_emit:
    mov rax, [r13-8]
    test al, 1
    jnz type_error
    cmp rax, 510
    ja bounds
    shr eax, 1
    call char
    mov eax, TRUE
    jmp replace

do_print:
    mov rax, [r13-8]
    call display
    mov al, 10
    call char
    mov eax, NIL
    jmp replace

display:
    cmp rsp, [guard]
    jb stack_error
    test al, 1
    jz .Ldecimal
    mov edx, 2
    mov esi, offset nil_text
    cmp rax, NIL
    je stdout
    mov esi, offset true_text
    cmp rax, TRUE
    je stdout
    mov esi, offset false_text
    cmp rax, FALSE
    je stdout
    cmp rax, FIRST_PTR
    jb .Lprocedure
    mov rdx, [rax-1]
    cmp dl, PAIR
    je .Lprint_pair
    lea rsi, [rax+PAY]
    cmp dl, BYTES
    je .Lraw
    cmp dl, SYMBOL
    je .Lname
    cmp dl, VECTOR
    je .Lprint_vector
.Lprocedure:
    mov esi, offset func_text
    mov edx, 12
    jmp stdout
.Lname:
    add rsi, 16
.Lraw:
    shr rdx, 8
    jmp stdout
.Ldecimal:
    sar rax, 1
    mov r8, rax
    jns .Lpositive
    neg rax
.Lpositive:
    mov esi, offset number+32
    mov edi, 10
.Ldigits:
    xor edx, edx
    div rdi
    add dl, '0'
    dec rsi
    mov [rsi], dl
    test rax, rax
    jnz .Ldigits
    test r8, r8
    jns .Lnum_out
    dec rsi
    mov byte ptr [rsi], '-'
.Lnum_out:
    mov edx, offset number+32
    sub rdx, rsi
    jmp stdout
.Lprint_pair:
    push rbx
    mov rbx, rax
    mov al, '('
    call char
.Lprint_item:
    mov rax, [rbx+PAY]
    call display
    mov rbx, [rbx+PAY+8]
    cmp rbx, NIL
    je .Lclose
    mov al, ' '
    call char
    unless_kind rbx, PAIR, .Ldotted
    jmp .Lprint_item
.Ldotted:
    mov al, '.'
    call char
    mov al, ' '
    call char
    mov rax, rbx
    call display
.Lclose:
    pop rbx
    mov al, ')'
    jmp char
.Lprint_vector:
    # Display cannot allocate. Mark and restore the header around recursion.
    bts qword ptr [rax-1], 63
    jnc .Lvec_start
    mov esi, offset cycle_text
    mov edx, 8
    jmp stdout
.Lvec_start:
    push rbx
    push rax
    push rbp
    mov rbx, rsi
    shr rdx, 8
    lea rbp, [rbx+rdx*8]
    mov al, '#'
    call char
    mov al, '('
    call char
.Lvec_item:
    cmp rbx, rbp
    jae .Lvec_done
    mov rax, [rbx]
    call display
    add rbx, 8
    cmp rbx, rbp
    jae .Lvec_done
    mov al, ' '
    call char
    jmp .Lvec_item
.Lvec_done:
    pop rbp
    pop rax
    btr qword ptr [rax-1], 63
    jmp .Lclose
