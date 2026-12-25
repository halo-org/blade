# Three optional T06 primitive opcodes for the optimized boot compiler.
# Interned symbols are static. Hash their arena slots, not pointer bits
# from a moving semispace. Name equality remains the collision test.
do_slot:
    mov rax, [r13-8]
    unless_kind rax, SYMBOL, type_error
    sub rax, offset symbols+1
    shr rax, 5
    and eax, 1023
    add eax, eax
    jmp replace

# (byte-prefix source length): copy only the used bytes. Keep both VM
# operands rooted until allocation returns, then reload the moved source.
do_prefix:
    mov rdi, [r13-16]
    unless_kind rdi, BYTES, type_error
    mov rcx, [rdi-1]
    shr rcx, 8
    mov rax, [r13-8]
    shr rax, 1
    jc type_error
    cmp rax, rcx
    ja bounds
    shl rax, 8
    or rax, BYTES
    call alloc
    mov rcx, [r13-8]
    shr rcx, 1
    sub r13, 8
    mov rsi, [r13-8]
    add rsi, PAY
    lea rdi, [rax+PAY]
    rep movsb
    mov byte ptr [rdi], 0
    jmp replace

# (store-le! image offset value width) -> next offset. Signed shifts
# sign-extend negative branch displacements. Check before writing a byte.
do_store_le:
    mov rsi, [r13-32]
    unless_kind rsi, BYTES, type_error
    mov rdi, [r13-24]
    shr rdi, 1
    jc type_error
    mov rax, [r13-16]
    sar rax, 1
    jc type_error
    mov rcx, [r13-8]
    shr rcx, 1
    jc type_error
    cmp rcx, 8
    ja bounds
    mov rdx, [rsi-1]
    shr rdx, 8
    lea r8, [rdi+rcx]
    cmp r8, rdx
    ja bounds
.Lstore_loop:
    test rcx, rcx
    jz .Lstored
    mov [rsi+PAY+rdi], al
    sar rax, 8
    inc rdi
    dec rcx
    jmp .Lstore_loop
.Lstored:
    sub r13, 24
    lea rax, [rdi*2]
    jmp replace
