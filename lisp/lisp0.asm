# Lisp0: x86-64 Linux. Assemble on stdin with seed/asm0.hex.
# Even words encode signed fixnums (x2). Immediate odds: nil=1, false=3,
# true=5, unbound=7, then tagged opcodes. Other odds point one byte past
# an aligned header (count << 8 | kind): pair=2 symbol=4 bytes=6 vector=8
# closure=10 box=12. Payload starts at +7. Heap addresses may move at allocation.
#
# asm0 produces a single RX segment. Allocate zeroed RW storage separately:
# 0x800000 dispatch, 0x800800 globals, 0x801000 buckets, 0x809000 digits,
# 0x900000 symbols, 0xd00000 static ASTs, 0x1900000 code, 0x2100000 values,
# 0x2300000 input. Refuse a relocated mapping. R10 is the context base.
    mov rax, 9
    mov rdi, 0x800000
    mov rsi, 0x2000000
    mov rdx, 3
    mov r10, 34
    mov r8, -1
    xor r9, r9
    syscall
    cmp rax, rdi
    jne oom
    mov r10, rax
    mov rax, 16777216  # bytes per semispace
    mov [r10+2128], rax

# Each opcode indexes a handler address and the parallel arity table.
# Save consecutive handlers in opcode order, then pop them into the
# table backwards. This avoids one disp32 store per opcode in the seed.
    mov rdi, rsp
    lea rax, do_end
    push rax  # 0 end
    lea rax, do_const
    push rax  # 1 const
    lea rax, do_get
    push rax  # 2 get
    lea rax, do_put
    push rax  # 3 put
    lea rax, do_local
    push rax  # 4 local
    lea rax, do_outer
    push rax  # 5 outer
    lea rax, do_lambda
    push rax  # 6 lambda
    lea rax, do_pop
    push rax  # 7 pop
    lea rax, do_jmp
    push rax  # 8 jmp
    lea rax, do_jf
    push rax  # 9 jf
    lea rax, do_call
    push rax  # 10 call
    lea rax, do_tail
    push rax  # 11 tail
    lea rax, do_ret
    push rax  # 12 ret
    lea rax, do_add
    push rax  # 13 +
    lea rax, do_sub
    push rax  # 14 -
    lea rax, do_mul
    push rax  # 15 *
    lea rax, do_div
    push rax  # 16 /
    lea rax, do_mod
    push rax  # 17 %
    lea rax, do_lt
    push rax  # 18 <
    lea rax, do_equal
    push rax  # 19 =
    lea rax, do_cons
    push rax  # 20 cons
    lea rax, do_car
    push rax  # 21 car
    lea rax, do_cdr
    push rax  # 22 cdr
    lea rax, do_null
    push rax  # 23 null?
    lea rax, do_pair
    push rax  # 24 pair?
    lea rax, do_number
    push rax  # 25 number?
    lea rax, do_symbol
    push rax  # 26 symbol?
    lea rax, do_is_bytes
    push rax  # 27 bytes?
    lea rax, do_is_vector
    push rax  # 28 vector?
    lea rax, do_vector
    push rax  # 29 vector
    lea rax, do_vref
    push rax  # 30 vector-ref
    lea rax, do_vset
    push rax  # 31 vector-set!
    lea rax, do_bytes
    push rax  # 32 make-bytes
    lea rax, do_bref
    push rax  # 33 bytes-ref
    lea rax, do_bset
    push rax  # 34 bytes-set!
    lea rax, do_length
    push rax  # 35 length
    lea rax, do_read
    push rax  # 36 read-file
    lea rax, do_write
    push rax  # 37 write-file
    lea rax, do_argv
    push rax  # 38 argv
    lea rax, do_print
    push rax  # 39 print
    lea rax, do_parse
    push rax  # 40 read
    lea rax, do_emit
    push rax  # 41 emit-byte
    lea rax, do_gc
    push rax  # 42 gc
    lea rax, do_gt
    push rax  # 43 >
    lea rax, do_le
    push rax  # 44 <=
    lea rax, do_ge
    push rax  # 45 >=
    lea rax, do_not
    push rax  # 46 not
    lea rax, do_setcar
    push rax  # 47 set-car!
    lea rax, do_setcdr
    push rax  # 48 set-cdr!
    lea rax, do_blen
    push rax  # 49 bytes-len
    lea rax, do_slice
    push rax  # 50 bytes-slice
    lea rax, do_beq
    push rax  # 51 bytes-eq?
    lea rax, do_all
    push rax  # 52 read-all-from-bytes
    lea rax, do_error
    push rax  # 53 error
    lea rax, do_symbytes
    push rax  # 54 symbol->bytes
    lea rax, do_assign
    push rax  # 55 lexical assignment
    lea rax, do_slot
    push rax  # 56 symbol-slot
    lea rax, do_store_le
    push rax  # 57 store-le!
    lea rax, do_assq
    push rax  # 58 assq
    lea rax, do_all
    push rax  # 59 read-s1

    sub rdi, rsp
    add rdi, r10
:install_dispatch
    sub rdi, 8
    pop rax
    mov [rdi], rax
    cmp rdi, r10
    jne install_dispatch

# Only compiled bytecode uses opcodes 64+primitive. They are not Lisp
# values, so they cannot be invoked with the wrong dynamic arity.
    lea rax, local_math
    mov [r10+616], rax  # 77 +
    mov [r10+624], rax  # 78 -
    lea rax, local_lt
    mov [r10+656], rax  # 82 <
    lea rax, local_car
    mov [r10+680], rax  # 85 car
    lea rax, local_cdr
    mov [r10+688], rax  # 86 cdr
    lea rax, local_pair
    mov [r10+704], rax  # 88 pair?

:_start
    mov rax, [rsp]
    dec rax
    je usage
    mov [r10+2056], rax  # argc
    mov rdi, rsp
    add rdi, 16
    mov [r10+2048], rdi  # args
    mov rax, rsp
    sub rax, 2097152
    mov [r10+2064], rax  # guard
    mov rdi, [rdi]
    call read_path
    mov rdi, 0x2300000  # input
    xor rax, rax
    test rcx, rcx
    je Linit_table
    db 0xf2 db 0xae  # repne scasb  # source cannot contain embedded NULs
    je syntax
:Linit_table
# Intern builtins with immutable primitive or special form tags.
    mov r11, 0x900000
    mov [r10+2096], r11  # symbols
    mov r11, 0x1900000
    mov [r10+2104], r11  # arena_end
    mov rbx, 0xd00000  # arena
    lea rsi, builtins
:Linit
    movb rbp, [rsi]
    inc rsi
    test rbp, rbp
    je Lcompile
    mov rdi, rsi
    call strlen
    mov rsi, rcx
    add rsi, rdi
    inc rsi
    call intern
    mov rdx, rbp
    shl rdx, 1
    inc rdx
    mov [rax+7], rdx
    cmp rdx, 121  # F_quote
    jne Linit
    mov [r10+2112], rax  # quote_sym
    jmp Linit
:Lcompile
    xor rbp, rbp
    mov rsi, 0x2300000  # input
    mov r15, 0x1900000  # code
:Lform
    call skip
    movb r11, [rsi]
    test r11, r11
    je Lrun
    call read_expr
    push rsi
    xor rdx, rdx
    call compile
    pop rsi
    mov r11, 7
    movb [r15], r11  # OP_pop
    inc r15
    jmp Lform
:Lrun
    xor r11, r11
    movb [r15], r11  # OP_end
    mov [r10+2120], rbx  # arena_top
    mov rax, 9  # mmap two semispaces
    xor rdi, rdi
    mov rsi, [r10+2128]
    shl rsi, 1  # semispace size
    mov rdx, 3
    push r10
    mov r10, 34
    mov r8, -1
    xor r9, r9
    syscall
    pop r10
    test rax, rax
    jl oom
    mov r12, rax
    mov [r10+2072], rax  # active
    add rax, [r10+2128]  # semispace size
    mov [r10+2080], rax  # spare
    mov [r10+2088], rax  # limit
    mov r14, 0x2100000  # values
    mov r11, 1
    mov [r14], r11  # NIL
    mov r13, r14
    add r13, 8
    mov r15, 0x1900000  # code
    jmp next

:do_end
    xor rdi, rdi
    jmp exit
:usage
    lea rsi, msg_usage
    mov rdx, 25
    jmp error
:syntax
    lea rsi, msg_syntax
    mov rdx, 22
    jmp error
:type_error
    lea rsi, msg_type_error
    mov rdx, 18
    jmp error
:arity_error
    lea rsi, msg_arity_error
    mov rdx, 19
    jmp error
:unbound
    lea rsi, msg_unbound
    mov rdx, 24
    jmp error
:bounds
    lea rsi, msg_bounds
    mov rdx, 35
    jmp error
:arithmetic
    lea rsi, msg_arithmetic
    mov rdx, 24
    jmp error
:io_error
    lea rsi, msg_io_error
    mov rdx, 18
    jmp error
:full
    lea rsi, msg_full
    mov rdx, 35
    jmp error
:stack_error
    lea rsi, msg_stack_error
    mov rdx, 19
    jmp error
:oom
    lea rsi, msg_oom
    mov rdx, 22
    jmp error

:error
    mov rdi, 2
    mov rax, 1
    syscall
    mov rdi, 1
:exit
    mov rax, 60
    syscall

# Intern [rdi, rdi+rcx). Symbol payload: global cell, chain, name.
# Only the global cell can contain a pointer into the moving heap.
:intern
    push rbp
    push rsi
# Use the top 12 bits after multiplicative mixing. The old low-byte
# index clustered numbered identifiers into long chains. 4096 heads fit
# between 0x801000 and 0x809000. Never read beyond a token's last byte.
    mov r9, rdi
    mov rdx, rcx
    mov r8, 0x9e3779b97f4a7c15
    xor rax, rax
:Lhash
    movb r11, [rdi]
    inc rdi
    xor rax, r11
    imul rax, r8
    dec rdx
    jne Lhash
    shr rax, 52
    mov r8, rax
    shl r8, 3
    add r8, 0x801000
    mov rax, [r8]
    mov rbp, rcx
:Lfind
    test rax, rax
    je Lintern
    mov rdx, [rax-1]
    shr rdx, 8
    cmp rdx, rbp
    jne Lchain
    mov rdi, r9
    mov rcx, rbp
    mov rsi, rax
    add rsi, 23
    db 0xf3 db 0xa6  # repe cmpsb
    je Lfound
:Lchain
    mov rax, [rax+15]
    jmp Lfind
:Lintern
    mov rax, [r10+2096]  # symbol_top
    mov rdi, rax
    add rdi, 24
    inc rax
    mov rdx, rbp
    add rdx, rdi
    add rdx, 8
    and rdx, -8
    cmp rdx, 0xd00000  # arena
    ja full
    mov [r10+2096], rdx  # symbol_top
    mov rcx, rbp
    shl rbp, 8
    or rbp, 4  # SYMBOL
    mov [rax-1], rbp
    mov r11, 7
    mov [rax+7], r11  # UNBOUND
    mov rdx, [r8]
    mov [rax+15], rdx
    mov [r8], rax
    mov rsi, r9
    db 0xf3 db 0xa4  # rep movsb
:Lfound
    pop rsi
    pop rbp
    ret

# During compilation use the static arena. Runtime read uses the active
# semispace directly and can never trigger a collection mid-datum.
:reader_pair
    mov r8, rbx
    add r8, 24
    cmp r8, [r10+2104]  # arena_cap
    ja full
    mov r11, 0x202
    mov [rbx], r11
    mov [rbx+8], rax
    mov [rbx+16], rdx
    mov rax, rbx
    inc rax
    add rbx, 24
    ret

:skip
    movb rax, [rsi]
    cmp rax, 32
    ja Lnonspace
    test rax, rax
    je Lready
    inc rsi
    jmp skip
:Lnonspace
    cmp rax, 59
    jne Lready
:Lcomment
    inc rsi
    movb r11, [rsi]
    test r11, r11
    je Lready
    movb r11, [rsi]
    cmp r11, 10
    jne Lcomment
    jmp skip
:Lready
    ret

# Read one datum at rsi. Iterate down list spines, recur on nesting.
:read_expr
    call skip
:read_ready
    cmp rsp, [r10+2064]  # guard
    jb stack_error
    test rax, rax
    je syntax
    inc rsi
    cmp rax, 41
    je syntax
    cmp rax, 40
    je Llist
    cmp rax, 34
    je Lstring
    cmp rax, 39
    jne Latom
    call read_expr
    mov rdx, 1  # NIL
    call reader_pair
    mov rdx, rax
    mov rax, [r10+2112]  # quote_sym
    jmp reader_pair
:Llist
    mov r11, 1
    push r11
    mov rdi, rsp
:Lmore
    call skip
    cmp rax, 41
    je Ldone_list
    push rdi
    call read_ready
    pop rdi
    mov rdx, 1  # NIL
    call reader_pair
    mov [rdi], rax
    mov rdi, rax
    add rdi, 15
    jmp Lmore
:Ldone_list
    inc rsi
    pop rax
    ret
:Lstring
    mov rdi, rbx
    add rdi, 8
:Lchar
    cmp rdi, [r10+2104]  # arena_cap
    jae full
    movb rax, [rsi]
    inc rsi
    test rax, rax
    je syntax
    cmp rax, 34
    je Ldone_string
    cmp rax, 92
    jne Lsave_char
    movb rax, [rsi]
    inc rsi
    test rax, rax
    je syntax
    cmp rax, 92
    je Lsave_char
    cmp rax, 34
    je Lsave_char
    cmp rax, 110
    jne Ltab
    mov rax, 10
    jmp Lsave_char
:Ltab
    cmp rax, 116
    jne Lcr
    mov rax, 9
    jmp Lsave_char
:Lcr
    cmp rax, 114
    jne Lnul
    mov rax, 13
    jmp Lsave_char
:Lnul
    cmp rax, 48
    jne Lescape
    xor rax, rax
    jmp Lsave_char
:Lescape
    cmp rax, 120
    jne syntax
    movb rdx, [rsi]
    call hex_digit
    mov rax, rdx
    shl rax, 4
    movb rdx, [rsi+1]
    call hex_digit
    or rax, rdx
    add rsi, 2
:Lsave_char
    db 0xaa  # stosb
    jmp Lchar
:Ldone_string
    mov r11, 0
    movb [rdi], r11
    mov rax, rbx
    inc rax
    mov rcx, rdi
    sub rcx, 8
    sub rcx, rbx
    shl rcx, 8
    or rcx, 6  # BYTES
    mov [rbx], rcx
    mov rbx, rdi
    add rbx, 8
    and rbx, -8
    ret
:Latom
    mov rdi, rsi
    dec rdi
:Lscan
    movb rax, [rsi]
    cmp rax, 32
    jbe Ltoken
    cmp rax, 40
    je Ltoken
    cmp rax, 41
    je Ltoken
    cmp rax, 59
    je Ltoken
    inc rsi
    jmp Lscan
:Ltoken
    mov rcx, rsi
    sub rcx, rdi
    cmp rcx, 3
    jne Lbool
    movb r11, [rdi+1]
    cmp r11, 105
    jne Lnumber
    movb r11, [rdi]
    cmp r11, 110
    jne Lnumber
    mov rax, 1  # NIL
    movb r11, [rdi+2]
    cmp r11, 108
    je Lreturn_atom
:Lbool
    cmp rcx, 2
    jne Lnumber
    mov rax, 5  # TRUE
    movb r11, [rdi+1]
    cmp r11, 116
    jne check_false
    movb r11, [rdi]
    cmp r11, 35
    je Lreturn_atom
:check_false
    mov rax, 3  # FALSE
    movb r11, [rdi+1]
    cmp r11, 102
    jne Lnumber
    movb r11, [rdi]
    cmp r11, 35
    je Lreturn_atom
    jmp Lnumber

# Convert one hex digit in rdx, rejecting malformed literals and escapes.
:hex_digit
    sub rdx, 48
    cmp rdx, 9
    jbe digit_ok
    or rdx, 32
    sub rdx, 49
    cmp rdx, 5
    ja syntax
    add rdx, 10
:digit_ok
    ret
:Lnumber
# read-s1: preserve digit-led tokens of at least 16 bytes as @symbols,
# matching the bootstrap compiler's u64 protection pass. Strings never
# enter this path. Use the now-idle file input scratch, not source mutation.
    cmp rcx, 16
    jb ordinary_number
    mov r11, [r10+2136]
    cmp r11, 59
    jne ordinary_number
    movb r11, [rdi]
    sub r11, 48
    cmp r11, 9
    ja ordinary_number
    cmp rcx, 0x400000
    jae full
    push rsi
    push rcx
    mov rsi, rdi
    mov rdi, 0x2300000
    mov r11, 64  # @
    movb [rdi], r11
    inc rdi
    db 0xf3 db 0xa4  # rep movsb
    pop rcx
    pop rsi
    inc rcx
    mov rdi, 0x2300000
    jmp intern
:ordinary_number
    mov r8, rdi
    xor rax, rax
    movb r11, [rdi]
    cmp r11, 57
    ja intern
    cmp r11, 45
    jne Lbase
    inc r8
    cmp r8, rsi
    je intern
:Lbase
    movb r11, [r8]
    cmp r11, 48
    jne Ldigit
    movb r11, [r8+1]
    or r11, 32
    cmp r11, 120
    jne Ldigit
    add r8, 2
    cmp r8, rsi
    je syntax
:Lhex
    movb rdx, [r8]
    call hex_digit
    mov r11, rax
    shr r11, 59
    jne arithmetic
    shl rax, 4
    or rax, rdx
    inc r8
    cmp r8, rsi
    jb Lhex
    jmp Lsign
:Ldigit
    movb rdx, [r8]
    sub rdx, 48
    cmp rdx, 9
    ja intern
    db 0x48 db 0x6b db 0xc0 db 0x0a  # imul rax, rax, 10
    jo arithmetic
    add rax, rdx
    jo arithmetic
    inc r8
    cmp r8, rsi
    jb Ldigit
:Lsign
    movb r11, [rdi]
    cmp r11, 45
    jne Lfixnum
    neg rax
:Lfixnum
    add rax, rax
    jo arithmetic
:Lreturn_atom
    ret

# A read starts with collection, then borrows the heap cursor until
# the complete datum (or list of datums) is built without safepoints.
:parse_start
    call collect
    mov rsi, [r13-8]
    test rsi, 1
    je type_error
    cmp rsi, 512
    jb type_error
    movb r11, [rsi-1]
    cmp r11, 6
    jne type_error
    mov rbp, [rsi-1]
    shr rbp, 8
    add rsi, 7  # PAY
    add rbp, rsi
    mov rbx, r12
    mov rax, [r10+2088]  # limit
    mov [r10+2104], rax  # arena_cap
    ret
:do_all
    mov [r10+2136], rax  # 52 ordinary, 59 preserve wide words
    call parse_start
    mov rax, 1
    push rax
    mov rdi, rsp
:all_more
    call skip
    test rax, rax
    je all_done
    push rdi
    call read_ready
    pop rdi
    mov rdx, 1
    call reader_pair
    mov [rdi], rax
    mov rdi, rax
    add rdi, 15
    jmp all_more
:all_done
    pop rax
    jmp parse_done
:do_parse
    mov [r10+2136], rax  # ordinary read
    call parse_start
    call read_expr
    push rax
    call skip
    pop rax
:parse_done
    cmp rsi, rbp
    jne syntax
    mov r12, rbx
    jmp replace
# Compiler: rax datum, rdx tail flag, rbp lexical scopes, r15 code cursor.
# Branch targets, constants and symbol-cell addresses are inline u64s.
:emit
    cmp r15, 0x20ffff0
    ja full
    movb [r15], r11
    inc r15
    ret

# r11 = object kind or the immediate tag bit (0 or 1). Only inspect
# a header after ruling out every non-pointer representation.
:kind
    mov r11, rax
    and r11, 1
    je kind_done
    cmp rax, 512
    jb kind_done
    movb r11, [rax-1]
:kind_done
    ret

# Pop from a known proper AST list in rdi.
:take
    cmp rdi, 1  # NIL
    je syntax
    mov rax, [rdi+7]
    mov rdi, [rdi+15]
    ret
:last
    call take
    cmp rdi, 1  # NIL
    jne syntax
    ret

# Resolve lexical references now, not on every execution. CF=1 on hit,
# rcx = slot, rdx = number of links from the current frame.
:lookup
    mov r8, rbp
    xor rdx, rdx
:Lscope
    test r8, r8
    je Lmiss
    mov r9, [r8+7]
    xor rcx, rcx
:Lslot
    cmp r9, 1  # NIL
    je Lparent
    cmp rax, [r9+7]
    je Lhit
    mov r9, [r9+15]
    inc rcx
    jmp Lslot
:Lparent
    mov r8, [r8+15]
    inc rdx
    jmp Lscope
:Lmiss
    db 0xf8  # clc
    ret
:Lhit
    db 0xf9  # stc
    ret

:compile
    cmp rsp, [r10+2064]  # guard
    jb stack_error
    push rdi
    push rdx
    call expr
    pop rdx
    pop rdi
    ret
:expr
    cmp rsp, [r10+2064]  # guard
    jb stack_error
    test rax, 1
    je literal
    cmp rax, 512  # FIRST_PTR
    jb literal
    movb r11, [rax-1]
    cmp r11, 2  # PAIR
    je application
    movb r11, [rax-1]
    cmp r11, 4  # SYMBOL
    jne literal
    call lookup
    jae Lglobal
    test rdx, rdx
    jne Lfree
    mov r11, 4  # emit local
    call emit
    movb [r15], rcx
    inc r15
    ret
:Lfree
    cmp rdx, 255
    ja full
    mov r11, 5  # emit outer
    call emit
    movb [r15], rdx
    movb [r15+1], rcx
    add r15, 2
    ret
:Lglobal
    mov r11, [rax+7]
    cmp r11, 121  # FORM_MIN
    jae syntax
    mov r11, 2  # emit get
    call emit
    add rax, 7  # PAY
    mov [r15], rax
    add r15, 8
    ret
:literal
    mov r11, 1  # emit const
    call emit
    mov [r15], rax
    add r15, 8
    ret

:application
    mov rdi, [rax+15]
    mov rax, [rax+7]
    call kind
    cmp r11, 4
    jne Ldynamic
    push rdx
    call lookup
    pop rdx
    jb Ldynamic
    mov rcx, [rax+7]
    cmp rcx, 121  # F_quote
    je Lquote
    cmp rcx, 123  # F_define
    je Ldefine
    cmp rcx, 125  # F_if
    je Lif
    cmp rcx, 127  # F_begin
    je Lbegin
    cmp rcx, 129  # F_lambda
    je Llambda
    cmp rcx, 131  # F_let
    je Llet
    cmp rcx, 133  # F_set
    je Ldefine
    cmp rcx, 7  # UNBOUND
    je Ldynamic
    shr rcx, 1  # direct primitive opcode
    jmp Largs
:Ldynamic
    push rdx
    xor rdx, rdx
    call compile
    pop rdx
    xor rcx, rcx
:Largs
    push r15  # first argument bytecode address
    push rdx
    push rcx
    xor r11, r11
    push r11
    xor rdx, rdx
:Larg
    cmp rdi, 1  # NIL
    je Lapply
    call take
    call compile
    mov r11, [rsp]
    inc r11
    mov [rsp], r11
    jmp Larg
:Lapply
    pop rax
    pop rcx
    pop rdx
    pop rsi
    cmp rax, 255
    ja arity_error
    test rcx, rcx
    je Lindirect
    lea r11, arity
    add r11, rcx
    movb r11, [r11]
    cmp rax, r11
    jne arity_error
# Fuse exact shapes only. A local is two bytes; an immediate is nine.
# Never reorder effects or fuse shadowed primitives (Ldynamic).
    mov r11, r15
    sub r11, rsi
    cmp r11, 2
    je unary_local
    cmp r11, 11
    jne ordinary
    movb r11, [rsi+2]
    cmp r11, 1  # const
    jne ordinary
    movb r11, [rsi+3]
    test r11, 1  # only fixnums
    jne ordinary
    cmp rcx, 13
    je fuse_local
    cmp rcx, 14
    je fuse_local
    cmp rcx, 18
    jne ordinary
    jmp fuse_local
:unary_local
    cmp rcx, 21
    jb ordinary
    cmp rcx, 24
    je fuse_local
    cmp rcx, 22
    ja ordinary
:fuse_local
    movb r11, [rsi]
    cmp r11, 4  # local
    jne ordinary
    add rcx, 64
    movb [rsi], rcx
    ret
:ordinary
    cmp r15, 0x20ffff0  # code_end-16
    ja full
    movb [r15], rcx
    inc r15
    ret
:Lindirect
    test rdx, rdx
    jne Ltail
    mov r11, 10  # emit call
    call emit
    jmp Largc
:Ltail
    mov r11, 11  # emit tail
    call emit
:Largc
    movb [r15], rax
    inc r15
    ret
:Lquote
    call last
    jmp literal
:Ldefine
# Definitions always bind global cells; formal parameters are local.
    call take
    call kind
    cmp r11, 4
    jne syntax
    cmp rcx, 133  # set! searches lexical scopes before globals
    jne bind_global
    call lookup
    jb bind_slot
    call Lglobal  # verify the old binding exists
    mov r11, 7  # emit pop
    call emit
    sub rax, 7
:bind_global
    mov r11, [rax+7]
    cmp r11, 7  # UNBOUND
    jne syntax
    add rax, 7  # PAY
    push rax
    call last
    xor rdx, rdx
    call compile
    pop rax
    mov r11, 3  # emit put
    call emit
    mov [r15], rax
    add r15, 8
    ret
:bind_slot
    cmp rdx, 255
    ja full
    push rdx
    push rcx
    call last
    xor rdx, rdx
    call compile
    pop rcx
    pop rdx
    mov r11, 55  # emit assign
    call emit
    movb [r15], rdx
    movb [r15+1], rcx
    add r15, 2
    ret
:Lif
    call take
    push rdx
    xor rdx, rdx
    call compile
    pop rdx
    mov r11, 9  # emit jf
    call emit
    push r15
    add r15, 8
    call take
    call compile
    test rdx, rdx
    jne then_return
    mov r11, 8  # emit jmp
    call emit
    pop rax
    push r15
    add r15, 8
    mov [rax], r15
    call last
    call compile
    pop rax
    mov [rax], r15
    ret
:then_return
    mov r11, 12
    call emit
    pop rax
    mov [rax], r15
    call last
    jmp expr
:Lbegin
    call take
    cmp rdi, 1  # NIL
    je expr
    push rdx
    xor rdx, rdx
    call compile
    pop rdx
    mov r11, 7  # emit pop
    call emit
    jmp Lbegin

# Lower (let ((x a) (y b)) body ...) to an immediate lambda call.
# Append both spines in source order so argument side effects stay ordered.
:Llet
    push rdx
    call take
    push rdi
    mov rdi, rax
    mov r11, 1
    push r11
    push r11
    mov r9, rsp
    mov rsi, rsp
    add rsi, 8
:let_more
    cmp rdi, 1
    je let_done
    call binding
    push rdi
    mov rdi, rax
    call binding
    mov rdx, 1
    call reader_pair
    mov [r9], rax
    mov r9, rax
    add r9, 15
    call last
    mov rdx, 1
    call reader_pair
    mov [rsi], rax
    mov rsi, rax
    add rsi, 15
    pop rdi
    jmp let_more
:let_done
    pop rax
    mov rdx, [rsp+8]
    call reader_pair
    mov rdi, rax
    call Llambda
    pop rdi
    add rsp, 8
    pop rdx
    xor rcx, rcx
    jmp Largs
:binding
    mov r11, rdi
    and r11, 1
    je syntax
    cmp rdi, 512
    jb syntax
    movb r11, [rdi-1]
    cmp r11, 2
    jne syntax
    jmp take

:Llambda
    call take
    push rax
    mov rax, 1  # NIL
    test rbp, rbp
    je Louter_count
    mov rax, [rbp+7]
:Louter_count
    call count_params
    mov r11, 6  # emit lambda
    call emit
    push r15
    movb [r15+8], rcx  # captured frame width
    add r15, 9
    mov rax, [rsp+8]
    call count_params
    movb [r15], rcx  # arity prefixes body
    inc r15
    mov rax, [rsp+8]
    mov rdx, rbp
    call reader_pair
    mov rbp, rax
    mov rdx, 1
    call Lbegin
    mov r11, 12  # emit ret
    call emit
    mov rbp, [rbp+15]
    pop rax
    add rsp, 8
    mov [rax], r15  # skip embedded body
    ret

:count_params
    xor rcx, rcx
:Lparam
    cmp rax, 1  # NIL
    je Lcounted
    call kind
    cmp r11, 2
    jne syntax
    mov r8, [rax+7]
    mov r11, r8
    and r11, 1
    je syntax
    cmp r8, 512
    jb syntax
    movb r11, [r8-1]
    cmp r11, 4
    jne syntax
    mov r9, [rax+15]
:Lunique
    cmp r9, 1  # NIL
    je Lunique_ok
    cmp r8, [r9+7]
    je syntax
    mov r9, [r9+15]
    jmp Lunique
:Lunique_ok
    inc rcx
    cmp rcx, 255
    ja arity_error
    mov rax, [rax+15]
    jmp Lparam
:Lcounted
    ret
# Runtime objects: header followed by count Lisp values, or count bytes
# plus a NUL for syscall paths. count is bounded by HEAP before tagging.
:words
    mov rcx, rax
    shr rcx, 8
    mov r11, rax
    and r11, 255
    cmp r11, 6  # BYTES
    jne Lword_count
    shr rcx, 3
    inc rcx
:Lword_count
    inc rcx
    ret

# Allocate a header in rax and reserve its payload. Allocation safepoints
# have no live mobile pointers in registers: operands remain on the VM
# value stack until allocation completes. Preserve rbx and rbp.
:alloc
    call words
    mov rdx, rcx
    shl rdx, 3
    add rdx, r12
    cmp rdx, [r10+2088]  # limit
    jbe Lfits
    push rax
    call collect
    pop rax
    call words
    mov rdx, rcx
    shl rdx, 3
    add rdx, r12
    cmp rdx, [r10+2088]  # limit
    ja oom
:Lfits
    mov [r12], rax
    mov rax, r12
    inc rax
    mov r12, rdx
    ret

# Cheney collection. A low bit in an old header marks a forwarding
# pointer. Quoted pairs can be mutated, so scan the static arena too.
:collect
    push rbx
    push rbp
    mov r12, [r10+2080]  # spare
    mov rbx, 0x2100000  # values
:Lroots
    cmp rbx, r13
    jae Lglobals
    call forward
    add rbx, 8
    jmp Lroots
:Lglobals
# Walk densely packed symbols rather than all 4096 hash buckets.
# Each record occupies align8(24 + name length + 1) bytes.
    mov rbp, 0x900000
:Lsymbol
    cmp rbp, [r10+2096]  # symbol_top
    jae static_roots
    mov rbx, rbp
    add rbx, 8  # global cell
    call forward
    mov rax, [rbp]
    shr rax, 8
    add rax, 32
    and rax, -8
    add rbp, rax
    jmp Lsymbol
:static_roots
    mov rbx, 0xd00000  # static arena contains only pairs and bytes
:static_next
    cmp rbx, [r10+2120]  # arena_top
    jae scan_heap
    mov rax, [rbx]
    cmp rax, 0x202
    jne static_bytes
    add rbx, 8
    call forward
    add rbx, 8
    call forward
    add rbx, 8
    jmp static_next
:static_bytes
    call words
    shl rcx, 3
    add rbx, rcx
    jmp static_next
:scan_heap
    mov rbx, [r10+2080]  # spare
:Lscan_next
    cmp rbx, r12
    jae Lflip
    mov rax, [rbx]
    call words
    mov rbp, rcx
    shl rbp, 3
    add rbp, rbx
    mov r11, rax
    and r11, 255
    cmp r11, 6  # BYTES
    je Lskip_payload
    add rbx, 8
:Lfields
    cmp rbx, rbp
    jae Lscan_next
    call forward
    add rbx, 8
    jmp Lfields
:Lskip_payload
    mov rbx, rbp
    jmp Lscan_next
:Lflip
    mov rax, [r10+2072]  # active
    mov rcx, [r10+2080]  # spare
    mov [r10+2072], rcx  # active
    mov [r10+2080], rax  # spare
    add rcx, [r10+2128]  # semispace size
    mov [r10+2088], rcx  # limit
    pop rbp
    pop rbx
    ret

:forward
    mov rsi, [rbx]
    mov r11, rsi
    and r11, 1
    je Lstatic
    cmp rsi, [r10+2072]  # active
    jb Lstatic
    cmp rsi, [r10+2088]  # limit
    jae Lstatic
    dec rsi
    mov rax, [rsi]
    mov r11, rax
    and r11, 1
    jne Lforwarded
    call words
    mov rdi, r12
    mov rdx, rsi
    db 0xf3 db 0x48 db 0xa5  # rep movsq
    mov rax, r12
    inc rax
    mov [rdx], rax
    mov r12, rdi
:Lforwarded
    mov [rbx], rax
:Lstatic
    ret
# VM: r15 IP, r14 frame, r13 next value slot, r12 allocation frontier.
# Frames contain callee, arguments and temporaries. The native stack
# holds return IPs and nonmoving frame bases, never unrooted heap values.
# Hot opcodes inline next: distinct indirect branch sites let the CPU
# predict common bytecode successors. The four raw bytes are jmp [r10+rax*8].
:push_result
    cmp r13, 0x2300000
    jae stack_error
    add r13, 8
:replace
    mov [r13-8], rax
:next
    movb rax, [r15]
    inc r15
    db 0x41 db 0xff db 0x24 db 0xc2  # jmp [r10+rax*8]
:do_const
    mov rax, [r15]
    add r15, 8
    cmp r13, 0x2300000
    jae stack_error
    mov [r13], rax
    add r13, 8
    movb rax, [r15]
    inc r15
    db 0x41 db 0xff db 0x24 db 0xc2  # jmp [r10+rax*8]
:do_get
    mov rax, [r15]
    mov rax, [rax]
    cmp rax, 7  # UNBOUND
    je unbound
    cmp r13, 0x2300000
    jae stack_error
    mov [r13], rax
    add r13, 8
    movb rax, [r15+8]
    add r15, 9
    db 0x41 db 0xff db 0x24 db 0xc2  # jmp [r10+rax*8]
:do_put
    mov rcx, [r15]
    add r15, 8
    mov rax, [r13-8]
    mov [rcx], rax
    jmp next
# Ordinary calls use raw stack slots. Only captured locals are boxed,
# once per frame slot, so closures and set! share the same location.
# r15 points to the slot index; boxes still reflect capture and set!.
:slot_kind
    movb rdi, [r15]
    inc r15
    db 0x49 db 0x8b db 0x44 db 0xfe db 8  # mov rax,[r14+rdi*8+8]
    call kind
    cmp r11, 12
    jne slot_ready
    mov rax, [rax+7]
    jmp kind
:slot_ready
    ret
:do_local
    movb rdi, [r15]
    inc r15
    db 0x49 db 0x8b db 0x44 db 0xfe db 8  # mov rax,[r14+rdi*8+8]
    test rax, 1
    jne local_object
    movb r11, [r15]
    cmp r11, 12
    je return_value
    cmp r13, 0x2300000
    jae stack_error
    mov [r13], rax
    add r13, 8
    mov rax, r11
    inc r15
    db 0x41 db 0xff db 0x24 db 0xc2  # jmp [r10+rax*8]
:local_object
    cmp rax, 512
    jb push_result
    movb r11, [rax-1]
    cmp r11, 12
    jne push_result
    jmp unbox
:local_car
    call slot_kind
    cmp r11, 2
    jne type_error
    mov rax, [rax+7]
    cmp r13, 0x2300000
    jae stack_error
    mov [r13], rax
    add r13, 8
    movb rax, [r15]
    inc r15
    db 0x41 db 0xff db 0x24 db 0xc2  # jmp [r10+rax*8]
:local_cdr
    call slot_kind
    cmp r11, 2
    jne type_error
    mov rax, [rax+15]
    cmp r13, 0x2300000
    jae stack_error
    mov [r13], rax
    add r13, 8
    movb rax, [r15]
    inc r15
    db 0x41 db 0xff db 0x24 db 0xc2  # jmp [r10+rax*8]
:local_pair
    call slot_kind
    movb rdi, [r15]
    cmp rdi, 9
    jne pair_value
    inc r15
    cmp r11, 2
    jne do_jmp
    movb rax, [r15+8]
    add r15, 9
    db 0x41 db 0xff db 0x24 db 0xc2  # jmp [r10+rax*8]
:pair_value
    cmp r11, 2
    jne local_no
:local_yes
    mov rax, 5
    jmp push_result
:local_no
    mov rax, 3
    jmp push_result
:local_math
    mov rdx, rax
    movb rdi, [r15]
    db 0x49 db 0x8b db 0x44 db 0xfe db 8  # mov rax,[r14+rdi*8+8]
    test rax, 1
    jne math_box
:math_ready
    mov rcx, [r15+2]
    add r15, 10
    cmp rdx, 77
    je local_add
    sub rax, rcx
    jo arithmetic
# A unary call frequently consumes a freshly computed argument.
:math_result
    cmp r13, 0x2300000
    jae stack_error
    mov [r13], rax
    add r13, 8
    movb rax, [r15]
    inc r15
    cmp rax, 10
    je do_call
    db 0x41 db 0xff db 0x24 db 0xc2  # jmp [r10+rax*8]
:local_add
    add rax, rcx
    jo arithmetic
    jmp math_result
:math_box
    call boxed_number
    jmp math_ready
:boxed_number
    call kind
    cmp r11, 12
    jne type_error
    mov rax, [rax+7]
    test rax, 1
    jne type_error
    ret
:local_lt
    movb rdi, [r15]
    db 0x49 db 0x8b db 0x44 db 0xfe db 8  # mov rax,[r14+rdi*8+8]
    test rax, 1
    jne lt_box
:lt_ready
    mov rcx, [r15+2]
    movb r11, [r15+10]
    add r15, 10
    cmp r11, 9  # jf: branch directly without materializing a boolean
    jne lt_value
    inc r15
    cmp rax, rcx
    jge do_jmp
    movb rax, [r15+8]
    add r15, 9
    db 0x41 db 0xff db 0x24 db 0xc2  # jmp [r10+rax*8]
:lt_box
    call boxed_number
    jmp lt_ready
:lt_value
    cmp rax, rcx
    jl local_yes
    jmp local_no
:unbox
    mov rax, [rax+7]
    jmp push_result
:do_outer
    call captured
    jmp unbox
:do_assign
    movb rcx, [r15]
    test rcx, rcx
    je assign_local
    call captured
    mov rdi, rax
    add rdi, 7
    jmp store_slot
:assign_local
    movb rdi, [r15+1]
    add r15, 2
    shl rdi, 3
    add rdi, r14
    add rdi, 8
    call box_slot
:store_slot
    mov rax, [r13-8]
    mov [rdi], rax
    jmp next
:captured
    movb rcx, [r15]
    movb rdx, [r15+1]
    add r15, 2
    mov rax, [r14]
:Llink
    dec rcx
    je Lcaptured
    mov rax, [rax+15]
    jmp Llink
:Lcaptured
    shl rdx, 3
    add rdx, rax
    mov rax, [rdx+23]
    ret
:box_slot
    mov rax, [rdi]
    call kind
    cmp r11, 12
    jne unboxed
    mov rdi, rax
    add rdi, 7
:unboxed
    ret
:do_lambda
    mov rbx, r14
    add rbx, 8
    movb rbp, [r15+8]
    shl rbp, 3
    add rbp, rbx
:box_more
    cmp rbx, rbp
    je make_closure
    mov rdi, rbx
    call box_slot
    cmp rdi, rbx
    jne box_next
    mov rax, 0x10c  # one-word box
    call alloc
    mov rdx, [rbx]
    mov [rax+7], rdx
    mov [rbx], rax
:box_next
    add rbx, 8
    jmp box_more
:make_closure
    movb rax, [r15+8]
    add rax, 2
    shl rax, 8
    or rax, 10  # CLOSURE
    call alloc
    mov rdi, rax
    add rdi, 7
    mov rdx, r15
    add rdx, 9
    mov [rdi], rdx
    add rdi, 8
    mov rsi, r14
    movb rcx, [r15+8]
    inc rcx
    db 0xf3 db 0x48 db 0xa5  # rep movsq
    mov r15, [r15]
    jmp push_result
:do_pop
    sub r13, 8
    jmp next
:do_jmp
    mov r15, [r15]
    movb rax, [r15]
    inc r15
    db 0x41 db 0xff db 0x24 db 0xc2  # jmp [r10+rax*8]
:do_jf
    sub r13, 8
    mov r11, [r13]
    cmp r11, 3  # FALSE
    je do_jmp
    add r15, 8
    movb rax, [r15]
    inc r15
    db 0x41 db 0xff db 0x24 db 0xc2  # jmp [r10+rax*8]

# Unary recursion can reuse the callee type established at frame entry.
# Test object identity each time: globals may have been reassigned.
:do_call
    movb rcx, [r15]
    inc r15
    cmp rcx, 1
    jne other_call
    mov rdx, [r13-16]
    cmp rdx, [r14]
    jne other_unary
    cmp rdx, 1  # initial frame sentinel instead of a closure
    je type_error
    mov rdx, [rdx+7]
    movb r11, [rdx]
    cmp r11, 1
    jne arity_error
    cmp rsp, [r10+2064]
    jb stack_error
    push r15
    push r14
    mov r14, r13
    sub r14, 16
    movb rax, [rdx+1]
    mov r15, rdx
    add r15, 2
    db 0x41 db 0xff db 0x24 db 0xc2  # jmp [r10+rax*8]
:other_unary
    mov rsi, r13
    sub rsi, 16
    jmp check_callee
:do_tail
    movb rcx, [r15]
    inc r15
:other_call
    mov rsi, rcx
    not rsi
    db 0x49 db 0x8d db 0x74 db 0xf5 db 0  # lea rsi,[r13+rsi*8] (callee)
    mov rdx, [rsi]
:check_callee
    test rdx, 1
    je type_error
    cmp rdx, 512  # FIRST_PTR
    jb Lprim_call
    movb r11, [rdx-1]
    cmp r11, 10  # CLOSURE
    jne type_error
    mov rdx, [rdx+7]
    movb r11, [rdx]
    cmp rcx, r11
    jne arity_error
    cmp rax, 11  # OP_tail
    je Lreuse
    cmp rsp, [r10+2064]  # guard
    jb stack_error
    push r15
    push r14
    mov r14, rsi
    jmp Lenter
:Lreuse
    mov rdi, r14
    inc rcx
:Ltail_arg
    db 0x48 db 0xa5  # movsq
    dec rcx
    jne Ltail_arg
    mov r13, rdi
:Lenter
    movb rax, [rdx+1]
    mov r15, rdx
    add r15, 2
    db 0x41 db 0xff db 0x24 db 0xc2  # jmp [r10+rax*8]
:Lprim_call
    cmp rdx, 27  # PRIM_MIN
    jb type_error
    cmp rdx, 121  # FORM_MIN
    jae type_error
    shr rdx, 1
    lea r11, arity
    add r11, rdx
    movb r11, [r11]
    cmp rcx, r11
    jne arity_error
    mov rdi, rsi
    add rsi, 8
    db 0xf3 db 0x48 db 0xa5  # rep movsq
    sub r13, 8
    mov rax, rdx
    db 0x41 db 0xff db 0x24 db 0xc2  # jmp [r10+rax*8]
:do_ret
    mov rax, [r13-8]
:return_value
    mov r13, r14
    add r13, 8
    mov [r14], rax
    pop r14
    pop r15
    movb rax, [r15]
    inc r15
    db 0x41 db 0xff db 0x24 db 0xc2  # jmp [r10+rax*8]

# Arithmetic is checked on tagged values; div/rem truncate toward zero.
:numbers
    sub r13, 8
    mov rax, [r13-8]
    mov rcx, [r13]
    mov rdx, rax
    or rdx, rcx
    test rdx, 1
    jne type_error
    ret
:do_add
    sub r13, 8
    mov rax, [r13-8]
    mov rcx, [r13]
    mov rdx, rax
    or rdx, rcx
    test rdx, 1
    jne type_error
    add rax, rcx
    jo arithmetic
    movb r11, [r15]
    cmp r11, 12
    je return_value
    mov [r13-8], rax
    mov rax, r11
    inc r15
    db 0x41 db 0xff db 0x24 db 0xc2  # jmp [r10+rax*8]
:do_sub
    call numbers
    sub rax, rcx
    jo arithmetic
    mov [r13-8], rax
    movb rax, [r15]
    inc r15
    db 0x41 db 0xff db 0x24 db 0xc2  # jmp [r10+rax*8]
:do_mul
    call numbers
    sar rcx, 1
    imul rax, rcx
    jo arithmetic
    jmp replace
:do_mod
:do_div
    mov r8, rax
    call numbers
    sar rcx, 1
    je arithmetic
    sar rax, 1
    cqo
    idiv rcx
    cmp r8, 17  # OP_mod
    jne Lquotient
    mov rax, rdx
:Lquotient
    add rax, rax
    jo arithmetic
    jmp replace
:do_gt
    call numbers
    cmp rax, rcx
    jg Lyes
    jmp Lno
:do_le
    call numbers
    cmp rax, rcx
    jle Lyes
    jmp Lno
:do_ge
    call numbers
    cmp rax, rcx
    jge Lyes
    jmp Lno
:do_not
    mov rax, [r13-8]
    cmp rax, 3
    je Lyes
    jmp Lno
:do_lt
    call numbers
    cmp rax, rcx
    jl Lyes
    jmp Lno
:do_equal
    sub r13, 8
    mov rax, [r13]
    cmp rax, [r13-8]
    je Lyes
    jmp Lno
:do_null
    mov r11, [r13-8]
    cmp r11, 1  # NIL
    je Lyes
    jmp Lno
:do_number
    movb r11, [r13-8]
    and r11, 1
    je Lyes
    jmp Lno
:do_symbol
    mov rax, [r13-8]
    call kind
    cmp r11, 4
    jne Lno
    jmp Lyes
:do_is_bytes
    mov rax, [r13-8]
    call kind
    cmp r11, 6
    jne Lno
    jmp Lyes
:do_is_vector
    mov rax, [r13-8]
    call kind
    cmp r11, 8
    jne Lno
    jmp Lyes
:do_pair
    mov rax, [r13-8]
    call kind
    cmp r11, 2
    jne Lno
:Lyes
    mov rax, 5  # TRUE
    mov [r13-8], rax
    movb rax, [r15]
    inc r15
    db 0x41 db 0xff db 0x24 db 0xc2  # jmp [r10+rax*8]
:Lno
    mov rax, 3  # FALSE
    mov [r13-8], rax
    movb rax, [r15]
    inc r15
    db 0x41 db 0xff db 0x24 db 0xc2  # jmp [r10+rax*8]

:do_cons
    mov rax, 0x202
    call alloc
    sub r13, 8
    mov rcx, [r13-8]
    mov [rax+7], rcx
    mov rcx, [r13]
    mov [rax+15], rcx
    jmp replace
:do_car
    xor rcx, rcx
    jmp Lfield
:do_cdr
    mov rcx, 8
:Lfield
    call pair_field
    mov rax, [r11]
    jmp replace
:do_setcar
    xor rcx, rcx
    jmp set_field
:do_setcdr
    mov rcx, 8
:set_field
    sub r13, 8
    call pair_field
    mov rax, [r13]
    mov [r11], rax
    jmp replace
:pair_field
    mov rax, [r13-8]
    call require_pair
    mov r11, rcx
    add r11, rax
    add r11, 7
    ret

:do_vector
    mov rdx, 8  # VECTOR
    jmp Lallocate
:do_bytes
    mov rdx, 6  # BYTES
:Lallocate
    mov rax, [r13-8]
    test rax, 1
    jne type_error
    mov r11, [r10+2128]
    shl r11, 1
    cmp rax, r11
    ja bounds
    shl rax, 7
    or rax, rdx
    call alloc
    mov rdi, rax
    add rdi, 7
    mov [r13-8], rax
    dec rcx
    xor rax, rax
    db 0xf3 db 0x48 db 0xab  # rep stosq
    jmp next

# Return the byte length in rcx, not tagged. Preserve rax.
:byte_length
    call kind
    cmp r11, 6
    jne type_error
    mov rcx, [rax-1]
    shr rcx, 8
    ret
# Hash interned symbols into 1024 slots for Lisp-side associative maps.
# Symbols do not move. The caller must still compare keys on collision.
:do_slot
    mov rax, [r13-8]
    call kind
    cmp r11, 4
    jne type_error
    sub rax, 0x900001
    shr rax, 5
    and rax, 1023
    shl rax, 1
    jmp replace

# (store-le! bytes offset value width) returns the next offset. Validate
# the entire 0..8 byte range before mutation. Negative branch displacements
# are sign-extended; high bits beyond the requested width are discarded.
:do_store_le
    sub r13, 24
    mov rax, [r13-8]
    call byte_length
    mov rdi, [r13]
    shr rdi, 1
    jb type_error
    mov rdx, [r13+8]
    sar rdx, 1
    jb type_error
    mov rsi, [r13+16]
    shr rsi, 1
    jb type_error
    cmp rsi, 8
    ja bounds
    mov r8, rdi
    add r8, rsi
    cmp r8, rcx
    ja bounds
    add rdi, rax
:store_next
    test rsi, rsi
    je stored
    movb [rdi+7], rdx
    inc rdi
    sar rdx, 8
    dec rsi
    jmp store_next
:stored
    mov rax, r8
    shl rax, 1
    jmp replace
:require_pair
    call kind
    cmp r11, 2
    jne type_error
    ret
# Identity-keyed association list search without recursive VM calls.
:do_assq
    sub r13, 8
    mov rcx, [r13]
:assq_more
    cmp rcx, 1
    je Lno
    mov rax, rcx
    call require_pair
    mov rax, [rcx+7]
    call require_pair
    mov rdi, [rax+7]
    cmp rdi, [r13-8]
    je replace
    mov rcx, [rcx+15]
    jmp assq_more
:do_blen
    mov rax, [r13-8]
    call byte_length
    mov rax, rcx
    shl rax, 1
    jmp replace
:do_beq
    sub r13, 8
    mov rax, [r13-8]
    call byte_length
    mov rdi, rax
    add rdi, 7
    mov rdx, rcx
    mov rax, [r13]
    call byte_length
    mov rsi, rax
    add rsi, 7
    cmp rdx, rcx
    jne Lno
    db 0xf3 db 0xa6  # repe cmpsb
    je Lyes
    jmp Lno

# Copy [lo,hi); reload source after allocation in case GC moved it.
:do_slice
    sub r13, 16
    mov rax, [r13-8]
    call byte_length
    mov rsi, [r13]
    shr rsi, 1
    jb type_error
    mov rdx, [r13+8]
    shr rdx, 1
    jb type_error
    cmp rdx, rcx
    ja bounds
    sub rdx, rsi
    jb bounds
    push rsi
    push rdx
    mov rax, rdx
    shl rax, 8
    or rax, 6
    call alloc
    pop rcx
    pop rsi
    add rsi, [r13-8]
    add rsi, 7
    jmp copy_payload
:do_symbytes
    mov rdi, [r13-8]
    test rdi, 1
    je type_error
    cmp rdi, 512
    jb type_error
    movb r11, [rdi-1]
    cmp r11, 4
    jne type_error
    mov rcx, [rdi-1]
    shr rcx, 8
    add rdi, 23  # names are interned outside the moving heap
    jmp Lcopy_bytes

:do_length
    mov rax, [r13-8]
    test rax, 1
    je type_error
    cmp rax, 512  # FIRST_PTR
    jb type_error
    mov rax, [rax-1]
    mov r11, rax
    and r11, 255
    cmp r11, 8  # VECTOR
    je Llen
    mov r11, rax
    and r11, 255
    cmp r11, 6  # BYTES
    jne type_error
:Llen
    shr rax, 8
    add rax, rax
    jmp replace

# Common ref/set: collapse operands, validate container and index first.
:index
    sub r13, 8
    mov rdi, [r13-8]
    test rdi, 1
    je type_error
    cmp rdi, 512  # FIRST_PTR
    jb type_error
    mov rcx, [rdi-1]
    mov r11, rcx
    and r11, 255
    cmp r11, rdx
    jne type_error
    shr rcx, 8
    mov rsi, [r13]
    shr rsi, 1
    jb type_error
    cmp rsi, rcx
    jae bounds
    ret
:do_vref
    mov rdx, 8  # VECTOR
    call index
    mov r11, rsi
    shl r11, 3
    add r11, rdi
    add r11, 7
    mov rax, [r11]
    jmp replace
:do_bref
    mov rdx, 6  # BYTES
    call index
    mov r11, rsi
    add r11, rdi
    add r11, 7
    movb rax, [r11]
    add rax, rax
    jmp replace
:do_vset
    sub r13, 8
    mov rdx, 8  # VECTOR
    call index
    mov rax, [r13+8]
    mov r11, rsi
    shl r11, 3
    add r11, rdi
    add r11, 7
    mov [r11], rax
    jmp replace
:do_bset
    sub r13, 8
    mov rdx, 6  # BYTES
    call index
    mov rax, [r13+8]
    test rax, 1
    jne type_error
    cmp rax, 510
    ja bounds
    mov rdx, rax
    shr rdx, 1
    mov r11, rsi
    add r11, rdi
    add r11, 7
    movb [r11], rdx
    jmp replace

:do_gc
    call collect
    mov rax, 5  # TRUE
    jmp push_result
# Linux x86-64 only. Paths supplied by Lisp are bytevectors with a
# guaranteed trailing NUL. Reject embedded terminators before openat.
:filename
    test rdi, 1
    je type_error
    cmp rdi, 512
    jb type_error
    movb r11, [rdi-1]
    cmp r11, 6
    jne type_error
    mov rcx, [rdi-1]
    shr rcx, 8
    je io_error
    mov rsi, rdi
    add rsi, 7
    mov rdi, rsi
    xor rax, rax
    db 0xf2 db 0xae  # repne scasb
    je io_error
    mov rdi, rsi
    ret

:strlen
    push rdi
    mov rcx, -1
    xor rax, rax
    db 0xf2 db 0xae  # repne scasb
    xor rcx, -1
    dec rcx
    pop rdi
    ret

:open_path
    mov rsi, rdi
    mov rdi, -100  # AT_FDCWD
    push r10
    mov r10, 493  # 0755 for new outputs
    mov rax, 257
    syscall
    pop r10
    test rax, rax
    jl io_error
    mov rdi, rax
    ret
:close_fd
    mov rax, 3
    syscall
    test rax, rax
    jl io_error
    ret

:read_path
    xor rdx, rdx
    call open_path
    mov rsi, 0x2300000  # input
:Lread
    mov rdx, 0x2700001  # input+INPUT+1
    sub rdx, rsi
    je full
    xor rax, rax
    syscall
    cmp rax, -4
    je Lread
    test rax, rax
    jl io_error
    je Leof
    add rsi, rax
    jmp Lread
:Leof
    call close_fd
    mov r11, 0
    movb [rsi], r11
    mov rcx, rsi
    sub rcx, 0x2300000  # input
    ret

:do_read
    mov rdi, [r13-8]
    call filename
    call read_path
    mov rdi, 0x2300000  # input
    jmp Lcopy_bytes
:do_argv
    mov rax, [r13-8]
    shr rax, 1
    jb type_error
    cmp rax, [r10+2056]  # argc
    jae Lno
    mov rdi, [r10+2048]  # args
    mov r11, rax
    shl r11, 3
    add r11, rdi
    mov rdi, [r11]
    call strlen
:Lcopy_bytes
    mov rax, rcx
    shl rax, 8
    or rax, 6  # BYTES
    push rdi
    push rcx
    call alloc
    pop rcx
    pop rsi
:copy_payload
    mov rdi, rax
    add rdi, 7
    db 0xf3 db 0xa4  # rep movsb
    mov r11, 0
    movb [rdi], r11
    jmp replace

:do_write
    mov rdi, [r13-16]
    call filename
    sub r13, 8
    mov r8, [r13]
    test r8, 1
    je type_error
    cmp r8, 512
    jb type_error
    movb r11, [r8-1]
    cmp r11, 6
    jne type_error
    mov rdx, 0x241  # O_WRONLY | O_CREAT | O_TRUNC
    call open_path
    mov rsi, r8
    add rsi, 7
    mov rdx, [r8-1]
    shr rdx, 8
    call write_all
    call close_fd
    mov rax, 5  # TRUE
    jmp replace

:write_all
    test rdx, rdx
    je Lwrote
:Lwrite
    mov rax, 1
    syscall
    cmp rax, -4
    je Lwrite
    cmp rax, 0
    jle io_error
    add rsi, rax
    sub rdx, rax
    jne Lwrite
:Lwrote
    ret

:char
    push rax
    mov rsi, rsp
    mov rdx, 1
    call stdout
    pop rax
    ret
:stdout
    mov rdi, 1
    jmp write_all

:do_emit
    mov rax, [r13-8]
    test rax, 1
    jne type_error
    cmp rax, 510
    ja bounds
    shr rax, 1
    call char
    mov rax, 5  # TRUE
    jmp replace

:do_error
    mov rax, [r13-8]
    call byte_length
    mov rsi, rax
    add rsi, 7
    mov rdx, rcx
    mov rdi, 2
    call write_all
    mov rax, 10
    push rax
    mov rsi, rsp
    mov rdx, 1
    jmp error

:do_print
    mov rax, [r13-8]
    call display
    mov rax, 10
    call char
    mov rax, 1  # NIL
    jmp replace

:display
    cmp rsp, [r10+2064]  # guard
    jb stack_error
    mov r11, rax
    and r11, 1
    je Ldecimal
    mov rdx, 2
    lea rsi, nil_text
    cmp rax, 1  # NIL
    je stdout
    lea rsi, true_text
    cmp rax, 5  # TRUE
    je stdout
    lea rsi, false_text
    cmp rax, 3  # FALSE
    je stdout
    cmp rax, 512  # FIRST_PTR
    jb Lprocedure
    mov rdx, [rax-1]
    mov r11, rdx
    and r11, 255
    cmp r11, 2  # PAIR
    je Lprint_pair
    mov rsi, rax
    add rsi, 7
    cmp r11, 6  # BYTES
    je Lraw
    cmp r11, 4  # SYMBOL
    je Lname
    cmp r11, 8  # VECTOR
    je Lprint_vector
:Lprocedure
    lea rsi, func_text
    mov rdx, 12
    jmp stdout
:Lname
    add rsi, 16
:Lraw
    shr rdx, 8
    jmp stdout
:Ldecimal
    sar rax, 1
    mov r8, rax
    jge Lpositive
    neg rax
:Lpositive
    mov rsi, 0x809020  # number+32
    mov rdi, 10
:Ldigits
    xor rdx, rdx
    db 0x48 db 0xf7 db 0xf7  # div rdi
    add rdx, 48
    dec rsi
    movb [rsi], rdx
    test rax, rax
    jne Ldigits
    test r8, r8
    jge Lnum_out
    dec rsi
    mov r11, 45
    movb [rsi], r11
:Lnum_out
    mov rdx, 0x809020  # number+32
    sub rdx, rsi
    jmp stdout
:Lprint_pair
    test rdx, rdx
    jl show_cycle
    push rbx
    push rbp
    mov rbp, rsp
    mov rbx, rax
    mov rax, 40
    call char
:Lprint_item
    cmp rsp, [r10+2064]  # guard
    jb stack_error
    push rbx
    mov r11, 0x8000000000000202
    mov [rbx-1], r11
    mov rax, [rbx+7]
    call display
    mov rbx, [rbx+15]
    cmp rbx, 1  # NIL
    je unmark_pairs
    mov rax, 32
    call char
    mov r11, rbx
    and r11, 1
    je Ldotted
    cmp rbx, 512
    jb Ldotted
    movb r11, [rbx-1]
    cmp r11, 2
    jne Ldotted
    mov r11, [rbx-1]
    test r11, r11
    jge Lprint_item
:Ldotted
    mov rax, 46
    call char
    mov rax, 32
    call char
    mov rax, rbx
    call display
:unmark_pairs
    pop rbx
    mov r11, 0x202
    mov [rbx-1], r11
    cmp rsp, rbp
    jb unmark_pairs
    pop rbp
:Lclose
    pop rbx
    mov rax, 41
    jmp char
:Lprint_vector
# Display cannot allocate. Mark and restore the header around recursion.
    db 0x48 db 0x0f db 0xba db 0x68 db 0xff db 0x3f  # bts qword ptr [rax-1], 63
    jae Lvec_start
:show_cycle
    lea rsi, cycle_text
    mov rdx, 8
    jmp stdout
:Lvec_start
    push rbx
    push rax
    push rbp
    mov rbx, rsi
    shr rdx, 8
    mov rbp, rdx
    shl rbp, 3
    add rbp, rbx
    mov rax, 35
    call char
    mov rax, 40
    call char
:Lvec_item
    cmp rbx, rbp
    jae Lvec_done
    mov rax, [rbx]
    call display
    add rbx, 8
    cmp rbx, rbp
    jae Lvec_done
    mov rax, 32
    call char
    jmp Lvec_item
:Lvec_done
    pop rbp
    pop rax
    db 0x48 db 0x0f db 0xba db 0x70 db 0xff db 0x3f  # btr qword ptr [rax-1], 63
    jmp Lclose
:nil_text "()"
:true_text "#t"
:false_text "#f"
:func_text "#<procedure>"
:cycle_text "#<cycle>"
:msg_usage "lisp0: need program path" db 10
:msg_syntax "lisp0: invalid syntax" db 10
:msg_type_error "lisp0: wrong type" db 10
:msg_arity_error "lisp0: wrong arity" db 10
:msg_unbound "lisp0: undefined symbol" db 10
:msg_bounds "lisp0: index or size out of bounds" db 10
:msg_arithmetic "lisp0: arithmetic error" db 10
:msg_io_error "lisp0: file error" db 10
:msg_full "lisp0: source or program too large" db 10
:msg_stack_error "lisp0: stack limit" db 10
:msg_oom "lisp0: heap exhausted" db 10

# Parallel tables: arity by opcode, then tagged builtin and form names.
:arity
    db 0 db 0 db 0 db 0 db 0 db 0 db 0 db 0  # 0
    db 0 db 0 db 0 db 0 db 0 db 2 db 2 db 2  # 8
    db 2 db 2 db 2 db 2 db 2 db 1 db 1 db 1  # 16
    db 1 db 1 db 1 db 1 db 1 db 1 db 2 db 3  # 24
    db 1 db 2 db 3 db 1 db 1 db 2 db 1 db 1  # 32
    db 1 db 1 db 0 db 2 db 2 db 2 db 1 db 2  # 40
    db 2 db 1 db 3 db 2 db 1 db 1 db 1 db 0  # 48
    db 1 db 4 db 2 db 1  # 56
:builtins
    db 13 "+" db 0
    db 14 "-" db 0
    db 15 "*" db 0
    db 16 "/" db 0
    db 17 "%" db 0
    db 18 "<" db 0
    db 19 "=" db 0
    db 20 "cons" db 0
    db 21 "car" db 0
    db 22 "cdr" db 0
    db 23 "null?" db 0
    db 24 "pair?" db 0
    db 25 "number?" db 0
    db 26 "symbol?" db 0
    db 27 "bytes?" db 0
    db 28 "vector?" db 0
    db 29 "vector" db 0
    db 30 "vector-ref" db 0
    db 31 "vector-set!" db 0
    db 32 "make-bytes" db 0
    db 33 "bytes-ref" db 0
    db 34 "bytes-set!" db 0
    db 35 "length" db 0
    db 36 "read-file" db 0
    db 37 "write-file" db 0
    db 38 "argv" db 0
    db 39 "print" db 0
    db 40 "read" db 0
    db 41 "emit-byte" db 0
    db 42 "gc" db 0
    db 43 ">" db 0
    db 44 "<=" db 0
    db 45 ">=" db 0
    db 46 "not" db 0
    db 47 "set-car!" db 0
    db 48 "set-cdr!" db 0
    db 49 "bytes-len" db 0
    db 50 "bytes-slice" db 0
    db 51 "bytes-eq?" db 0
    db 52 "read-all-from-bytes" db 0
    db 53 "error" db 0
    db 54 "symbol->bytes" db 0
    db 19 "eq?" db 0
    db 19 "==" db 0
    db 35 "vector-len" db 0
    db 56 "symbol-slot" db 0
    db 57 "store-le!" db 0
    db 58 "assq" db 0
    db 59 "read-s1" db 0
    db 60 "quote" db 0
    db 61 "define" db 0
    db 62 "if" db 0
    db 63 "begin" db 0
    db 64 "lambda" db 0
    db 65 "let" db 0
    db 66 "set!" db 0
    db 0
