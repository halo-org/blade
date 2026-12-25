.bss
.balign 8
quote_sym: .skip 8
.text

# Intern [rdi, rdi+rcx). Symbol payload: global cell, chain, name.
# Only the global cell can contain a pointer into the moving heap.
intern:
    push rsi
    xor edx, edx
    xor eax, eax
.Lhash:
    imul eax, eax, 33
    xor al, [rdi+rdx]
    inc rdx
    cmp rdx, rcx
    jb .Lhash
    movzx eax, al
    lea r8, [buckets+rax*8]
    mov rax, [r8]
    mov r9, rdi
    mov r10, rcx
.Lfind:
    test rax, rax
    jz .Lintern
    mov rdx, [rax-1]
    shr rdx, 8
    cmp rdx, r10
    jne .Lchain
    mov rdi, r9
    mov rcx, r10
    lea rsi, [rax+PAY+16]
    repe cmpsb
    je .Lfound
.Lchain:
    mov rax, [rax+PAY+8]
    jmp .Lfind
.Lintern:
    mov rax, [symbol_top]
    lea rdi, [rax+24]
    inc rax
    lea rdx, [rdi+r10+8]
    and rdx, -8
    cmp rdx, offset arena
    ja full
    mov [symbol_top], rdx
    mov rcx, r10
    shl r10, 8
    or r10, SYMBOL
    mov [rax-1], r10
    mov qword ptr [rax+PAY], UNBOUND
    mov rdx, [r8]
    mov [rax+PAY+8], rdx
    mov [r8], rax
    mov rsi, r9
    rep movsb
.Lfound:
    pop rsi
    ret

# During compilation use the static arena. Runtime read uses the active
# semispace directly and can never trigger a collection mid-datum.
reader_pair:
    lea r8, [rbx+24]
    cmp r8, [arena_cap]
    ja full
    mov qword ptr [rbx], (2 << 8) | PAIR
    mov [rbx+8], rax
    mov [rbx+16], rdx
    lea rax, [rbx+1]
    add rbx, 24
    ret

skip:
    mov al, [rsi]
    test al, al
    jz .Lready
    cmp al, ';'
    je .Lcomment
    cmp al, 32
    ja .Lready
    inc rsi
    jmp skip
.Lcomment:
    inc rsi
    cmp byte ptr [rsi], 0
    je .Lready
    cmp byte ptr [rsi], 10
    jne .Lcomment
    jmp skip
.Lready:
    ret

# Read one datum at rsi. Iterate down list spines, recur on nesting.
read_expr:
    cmp rsp, [guard]
    jb stack_error
    call skip
    test al, al
    jz syntax
    inc rsi
    cmp al, ')'
    je syntax
    cmp al, '('
    je .Llist
    cmp al, 34
    je .Lstring
    cmp al, 39
    jne .Latom
    call read_expr
    mov edx, NIL
    call reader_pair
    mov rdx, rax
    mov rax, [quote_sym]
    jmp reader_pair
.Llist:
    push NIL
    mov rdi, rsp
.Lmore:
    call skip
    cmp al, ')'
    je .Ldone_list
    push rdi
    call read_expr
    pop rdi
    mov edx, NIL
    call reader_pair
    mov [rdi], rax
    lea rdi, [rax+PAY+8]
    jmp .Lmore
.Ldone_list:
    inc rsi
    pop rax
    ret
.Lstring:
    lea rdi, [rbx+8]
.Lchar:
    cmp rdi, [arena_cap]
    jae full
    lodsb
    test al, al
    jz syntax
    cmp al, 34
    je .Ldone_string
    cmp al, 92
    jne .Lsave_char
    lodsb
    test al, al
    jz syntax
    cmp al, 'n'
    jne .Lsave_char
    mov al, 10
.Lsave_char:
    stosb
    jmp .Lchar
.Ldone_string:
    mov byte ptr [rdi], 0
    lea rax, [rbx+1]
    lea rcx, [rdi-8]
    sub rcx, rbx
    shl rcx, 8
    or rcx, BYTES
    mov [rbx], rcx
    lea rbx, [rdi+8]
    and rbx, -8
    ret
.Latom:
    lea rdi, [rsi-1]
.Lscan:
    mov al, [rsi]
    cmp al, 32
    jbe .Ltoken
    cmp al, '('
    je .Ltoken
    cmp al, ')'
    je .Ltoken
    cmp al, ';'
    je .Ltoken
    inc rsi
    jmp .Lscan
.Ltoken:
    mov rcx, rsi
    sub rcx, rdi
    cmp rcx, 3
    jne .Lbool
    cmp word ptr [rdi], 0x696e
    jne .Lnumber
    mov eax, NIL
    cmp byte ptr [rdi+2], 'l'
    je .Lreturn_atom
.Lbool:
    cmp rcx, 2
    jne .Lnumber
    mov eax, TRUE
    cmp word ptr [rdi], 0x7423
    je .Lreturn_atom
    mov eax, FALSE
    cmp word ptr [rdi], 0x6623
    je .Lreturn_atom
.Lnumber:
    mov r8, rdi
    xor eax, eax
    cmp byte ptr [rdi], '-'
    jne .Ldigit
    inc r8
    cmp r8, rsi
    je intern
.Ldigit:
    movzx edx, byte ptr [r8]
    sub edx, '0'
    cmp edx, 9
    ja intern
    imul rax, rax, 10
    jo arithmetic
    add rax, rdx
    jo arithmetic
    inc r8
    cmp r8, rsi
    jb .Ldigit
    cmp byte ptr [rdi], '-'
    jne .Lfixnum
    neg rax
.Lfixnum:
    add rax, rax
    jo arithmetic
.Lreturn_atom:
    ret

# Parse exactly one bytevector datum, rooting its source across GC.
# No more compilation occurs, so the reader can borrow the heap cursor.
do_parse:
    call collect
    mov rsi, [r13-8]
    unless_kind rsi, BYTES, type_error
    mov rbp, [rsi-1]
    shr rbp, 8
    add rsi, PAY
    add rbp, rsi
    mov rbx, r12
    mov rax, [limit]
    mov [arena_cap], rax
    call read_expr
    push rax
    call skip
    pop rax
    cmp rsi, rbp
    jne syntax
    mov r12, rbx
    jmp replace
