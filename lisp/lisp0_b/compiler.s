# rax datum, edx tail position, rbp chain of parameter lists, r15 code.
# Absolute 32-bit targets refer only to nonmoving .bss addresses.
.macro emit instr
    cmp r15, offset code_end-16
    ja full
    mov byte ptr [r15], OP_\instr
    inc r15
.endm

# Pop from a known proper AST list in rdi.
take:
    cmp rdi, NIL
    je syntax
    mov rax, [rdi+PAY]
    mov rdi, [rdi+PAY+8]
    ret
last:
    call take
    cmp rdi, NIL
    jne syntax
    ret

# Resolve lexical references now, not on every execution. CF=1 on hit,
# ecx = slot, edx = number of links from the current frame.
lookup:
    mov r8, rbp
    xor edx, edx
.Lscope:
    test r8, r8
    jz .Lmiss
    mov r9, [r8+PAY]
    xor ecx, ecx
.Lslot:
    cmp r9, NIL
    je .Lparent
    cmp rax, [r9+PAY]
    je .Lhit
    mov r9, [r9+PAY+8]
    inc ecx
    jmp .Lslot
.Lparent:
    mov r8, [r8+PAY+8]
    inc edx
    jmp .Lscope
.Lmiss:
    clc
    ret
.Lhit:
    stc
    ret

compile:
    cmp rsp, [guard]
    jb stack_error
    push rdi
    push rdx
    call expr
    pop rdx
    pop rdi
    ret
expr:
    test al, 1
    jz literal
    cmp rax, FIRST_PTR
    jb literal
    cmp byte ptr [rax-1], PAIR
    je application
    cmp byte ptr [rax-1], SYMBOL
    jne literal
    call lookup
    jnc .Lglobal
    test edx, edx
    jnz .Lfree
    emit local
    mov [r15], cl
    inc r15
    ret
.Lfree:
    cmp edx, 255
    ja full
    emit outer
    mov [r15], dl
    mov [r15+1], cl
    add r15, 2
    ret
.Lglobal:
    cmp qword ptr [rax+PAY], FORM_MIN
    jae syntax
    emit get
    add eax, PAY
    mov [r15], eax
    add r15, 4
    ret
literal:
    emit const
    mov [r15], rax
    add r15, 8
    ret

application:
    mov rdi, [rax+PAY+8]
    mov rax, [rax+PAY]
    unless_kind rax, SYMBOL, .Ldynamic
    push rdx
    call lookup
    pop rdx
    jc .Ldynamic
    mov rcx, [rax+PAY]
    cmp ecx, F_quote
    je .Lquote
    cmp ecx, F_define
    je .Ldefine
    cmp ecx, F_if
    je .Lif
    cmp ecx, F_begin
    je .Lbegin
    cmp ecx, F_lambda
    je .Llambda
    cmp ecx, UNBOUND
    je .Ldynamic
    shr ecx, 1                        # direct primitive opcode
    jmp .Largs
.Ldynamic:
    push rdx
    xor edx, edx
    call compile
    pop rdx
    xor ecx, ecx
.Largs:
    push rdx
    push rcx
    push 0
    xor edx, edx
.Larg:
    cmp rdi, NIL
    je .Lapply
    call take
    call compile
    inc qword ptr [rsp]
    jmp .Larg
.Lapply:
    pop rax
    pop rcx
    pop rdx
    cmp eax, 255
    ja arity_error
    test ecx, ecx
    jz .Lindirect
    cmp al, [arity+rcx]
    jne arity_error
    cmp r15, offset code_end-16
    ja full
    mov [r15], cl
    inc r15
    ret
.Lindirect:
    test edx, edx
    jnz .Ltail
    emit call
    jmp .Largc
.Ltail:
    emit tail
.Largc:
    mov [r15], al
    inc r15
    ret
.Lquote:
    call last
    jmp literal
.Ldefine:
    # Definitions always bind global cells; formal parameters are local.
    call take
    unless_kind rax, SYMBOL, syntax
    cmp qword ptr [rax+PAY], UNBOUND
    jne syntax
    add eax, PAY
    push rax
    call last
    xor edx, edx
    call compile
    pop rax
    emit put
    mov [r15], eax
    add r15, 4
    ret
.Lif:
    call take
    push rdx
    xor edx, edx
    call compile
    pop rdx
    emit jf
    push r15
    add r15, 4
    call take
    call compile
    emit jmp
    pop rax
    push r15
    add r15, 4
    mov [rax], r15d
    call last
    call compile
    pop rax
    mov [rax], r15d
    ret
.Lbegin:
    call take
    cmp rdi, NIL
    je expr
    push rdx
    xor edx, edx
    call compile
    pop rdx
    emit pop
    jmp .Lbegin
.Llambda:
    call take
    push rax
    mov eax, NIL
    test rbp, rbp
    jz .Louter_count
    mov rax, [rbp+PAY]
.Louter_count:
    call count_params
    emit lambda
    push r15
    mov [r15+4], cl                  # captured frame width
    add r15, 5
    mov rax, [rsp+8]
    call count_params
    mov [r15], cl                    # arity prefixes body
    inc r15
    mov rax, [rsp+8]
    mov rdx, rbp
    call reader_pair
    mov rbp, rax
    call last
    mov edx, 1
    call compile
    emit ret
    mov rbp, [rbp+PAY+8]
    pop rax
    add rsp, 8
    mov [rax], r15d                  # skip embedded body
    ret

count_params:
    xor ecx, ecx
.Lparam:
    cmp rax, NIL
    je .Lcounted
    unless_kind rax, PAIR, syntax
    mov r8, [rax+PAY]
    unless_kind r8, SYMBOL, syntax
    mov r9, [rax+PAY+8]
.Lunique:
    cmp r9, NIL
    je .Lunique_ok
    cmp r8, [r9+PAY]
    je syntax
    mov r9, [r9+PAY+8]
    jmp .Lunique
.Lunique_ok:
    inc ecx
    cmp ecx, 255
    ja arity_error
    mov rax, [rax+PAY+8]
    jmp .Lparam
.Lcounted:
    ret
