# r15 IP, r14 frame, r13 next stack slot, r12 heap frontier. Native
# stack holds return IPs and frame bases, never heap values. Frames are
# [callee, arguments..., temporaries...]. No frame allocation on the heap.
# Keep distinct indirect branch sites so each opcode can predict its
# own common successors. Small tail frames use a short forward copy.
.macro dispatch_next
    movzx eax, byte ptr [r15]
    inc r15
    jmp [dispatch+rax*8]
.endm
next:
    dispatch_next
.macro push_result
    cmp r13, offset stack_end
    jae stack_error
    mov [r13], rax
    add r13, 8
    dispatch_next
.endm
.macro replace_result
    mov [r13-8], rax
    dispatch_next
.endm
replace:
    replace_result

do_const:
    mov rax, [r15]
    add r15, 8
    push_result
do_get:
    mov eax, [r15]
    add r15, 4
    mov rax, [rax]
    cmp rax, UNBOUND
    je unbound
    push_result
do_put:
    mov ecx, [r15]
    add r15, 4
    mov rax, [r13-8]
    mov [rcx], rax
    dispatch_next
do_local:
    movzx eax, byte ptr [r15]
    inc r15
    mov rax, [r14+8+rax*8]
    push_result
do_outer:
    movzx ecx, byte ptr [r15]
    movzx edx, byte ptr [r15+1]
    add r15, 2
    mov rax, [r14]
.Llink:
    dec ecx
    jz .Lcaptured
    mov rax, [rax+PAY+8]
    jmp .Llink
.Lcaptured:
    mov rax, [rax+PAY+16+rdx*8]
    push_result
do_lambda:
    # Capture only when constructing a closure, never on calls to it.
    movzx eax, byte ptr [r15+4]
    add eax, 2
    shl eax, 8
    or eax, CLOSURE
    call alloc
    lea rdi, [rax+PAY]
    lea rdx, [r15+5]
    mov [rdi], rdx
    add rdi, 8
    mov rsi, r14
    movzx ecx, byte ptr [r15+4]
    inc ecx
    rep movsq
    mov r15d, [r15]
    push_result
do_pop:
    sub r13, 8
    dispatch_next
do_jmp:
    mov r15d, [r15]
    dispatch_next
do_jf:
    sub r13, 8
    cmp qword ptr [r13], FALSE
    je do_jmp
    add r15, 4
    dispatch_next

do_call:
do_tail:
    movzx ecx, byte ptr [r15]
    inc r15
    mov rsi, rcx
    not rsi
    lea rsi, [r13+rsi*8]             # first word = callee
    mov rdx, [rsi]
    test dl, 1
    jz type_error
    cmp rdx, FIRST_PTR
    jb .Lprim_call
    cmp byte ptr [rdx-1], CLOSURE
    jne type_error
    mov rdx, [rdx+PAY]
    cmp cl, [rdx]
    jne arity_error
    cmp eax, OP_tail
    je .Lreuse
    cmp rsp, [guard]
    jb stack_error
    push r15
    push r14
    mov r14, rsi
    jmp .Lenter
.Lreuse:
    mov rdi, r14
    inc ecx
.Ltail_arg:
    movsq
    dec ecx
    jnz .Ltail_arg
    mov r13, rdi
.Lenter:
    lea r15, [rdx+1]
    dispatch_next
.Lprim_call:
    cmp edx, PRIM_MIN
    jb type_error
    cmp edx, FORM_MIN
    jae type_error
    shr edx, 1
    cmp cl, [arity+rdx]
    jne arity_error
    mov rdi, rsi
    add rsi, 8
    rep movsq
    sub r13, 8
    mov eax, edx
    jmp [dispatch+rax*8]
do_ret:
    mov rax, [r13-8]
    lea r13, [r14+8]
    mov [r14], rax
    pop r14
    pop r15
    dispatch_next

# Arithmetic is checked on tagged values; div/rem truncate toward zero.
.macro numbers
    sub r13, 8
    mov rax, [r13-8]
    mov rcx, [r13]
    mov edx, eax
    or edx, ecx
    test dl, 1
    jnz type_error
.endm
do_add:
    numbers
    add rax, rcx
    jo arithmetic
    replace_result
do_sub:
    numbers
    sub rax, rcx
    jo arithmetic
    replace_result
do_mul:
    numbers
    sar rcx, 1
    imul rax, rcx
    jo arithmetic
    replace_result
do_mod:
do_div:
    mov r8d, eax
    numbers
    sar rcx, 1
    jz arithmetic
    sar rax, 1
    cqo
    idiv rcx
    cmp r8d, OP_mod
    jne .Lquotient
    mov rax, rdx
.Lquotient:
    add rax, rax
    jo arithmetic
    replace_result
do_lt:
    numbers
    cmp rax, rcx
    jl .Lyes
    jmp .Lno
do_equal:
    sub r13, 8
    mov rax, [r13]
    cmp rax, [r13-8]
    je .Lyes
    jmp .Lno
do_null:
    cmp qword ptr [r13-8], NIL
    je .Lyes
    jmp .Lno
do_number:
    test byte ptr [r13-8], 1
    jz .Lyes
    jmp .Lno
do_symbol:
    mov rax, [r13-8]
    unless_kind rax, SYMBOL, .Lno
    jmp .Lyes
do_is_bytes:
    mov rax, [r13-8]
    unless_kind rax, BYTES, .Lno
    jmp .Lyes
do_is_vector:
    mov rax, [r13-8]
    unless_kind rax, VECTOR, .Lno
    jmp .Lyes
do_pair:
    mov rax, [r13-8]
    unless_kind rax, PAIR, .Lno
.Lyes:
    mov eax, TRUE
    replace_result
.Lno:
    mov eax, FALSE
    replace_result

do_cons:
    mov eax, (2 << 8) | PAIR
    call alloc
    sub r13, 8
    mov rcx, [r13-8]
    mov [rax+PAY], rcx
    mov rcx, [r13]
    mov [rax+PAY+8], rcx
    replace_result
do_car:
    xor ecx, ecx
    jmp .Lfield
do_cdr:
    mov ecx, 8
.Lfield:
    mov rax, [r13-8]
    unless_kind rax, PAIR, type_error
    mov rax, [rax+PAY+rcx]
    replace_result

do_vector:
    mov edx, VECTOR
    jmp .Lallocate
do_bytes:
    mov edx, BYTES
.Lallocate:
    mov rax, [r13-8]
    test al, 1
    jnz type_error
    cmp rax, HEAP*2
    ja bounds
    shl rax, 7
    or rax, rdx
    call alloc
    lea rdi, [rax+PAY]
    mov [r13-8], rax
    dec rcx
    xor eax, eax
    rep stosq
    dispatch_next

do_length:
    mov rax, [r13-8]
    test al, 1
    jz type_error
    cmp rax, FIRST_PTR
    jb type_error
    mov rax, [rax-1]
    cmp al, VECTOR
    je .Llen
    cmp al, BYTES
    jne type_error
.Llen:
    shr rax, 8
    add rax, rax
    replace_result

# Common ref/set: collapse operands, validate container and index first.
index:
    sub r13, 8
    mov rdi, [r13-8]
    test dil, 1
    jz type_error
    cmp rdi, FIRST_PTR
    jb type_error
    mov rcx, [rdi-1]
    cmp cl, dl
    jne type_error
    shr rcx, 8
    mov rsi, [r13]
    shr rsi, 1
    jc type_error
    cmp rsi, rcx
    jae bounds
    ret
do_vref:
    mov dl, VECTOR
    call index
    mov rax, [rdi+PAY+rsi*8]
    replace_result
do_bref:
    mov dl, BYTES
    call index
    movzx eax, byte ptr [rdi+PAY+rsi]
    add eax, eax
    replace_result
do_vset:
    sub r13, 8
    mov dl, VECTOR
    call index
    mov rax, [r13+8]
    mov [rdi+PAY+rsi*8], rax
    replace_result
do_bset:
    sub r13, 8
    mov dl, BYTES
    call index
    mov rax, [r13+8]
    test al, 1
    jnz type_error
    cmp rax, 510
    ja bounds
    mov edx, eax
    shr edx, 1
    mov [rdi+PAY+rsi], dl
    replace_result

do_gc:
    call collect
    mov eax, TRUE
    push_result
