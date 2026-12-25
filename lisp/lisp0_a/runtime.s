.intel_syntax noprefix
.global _start

# Lisp words: signed fixnums shifted by 3; pointers tagged in bits 0-2.
# A header holds the field count shifted by 3 plus the pointer tag.
# Byte objects count bytes instead of fields and have an extra trailing NUL.
.equ PAIR, 1
.equ SYM, 2
.equ BYTES, 3
.equ VEC, 4
.equ FUN, 5
.equ PRIM, 6
.equ NIL, 7
.equ FALSE, 15
.equ TRUE, 23
.equ UNBOUND, 31
.ifndef HEAP_KB
.equ HEAP_KB, 1024
.endif
.equ SPACE, HEAP_KB * 1024

.bss
.balign 8
stack_top: .skip 8
spare:     .skip 8
symbols:   .skip 8
quote_sym: .skip 8
scratch:   .skip SPACE + 1

.text
_start:
    mov [rip+stack_top], rsp
    mov eax, 9                    # mmap two semispaces
    xor edi, edi
    mov esi, 2*SPACE
    mov edx, 3
    mov r10d, 34
    mov r8, -1
    xor r9d, r9d
    syscall
    test rax, rax
    js out_of_memory
    mov r15, rax
    lea r14, [r15+SPACE]
    mov [rip+spare], r14
    mov qword ptr [rip+symbols], NIL

    lea rbx, [rip+primitives]
install:
    lea rsi, [rbx+9]
    call c_string
    mov r12, [rax-BYTES]
    shr r12, 3
    call intern
    lea rcx, [rbx+PRIM]
    mov [rax+24-SYM], rcx
    lea rbx, [rbx+r12+17]        # round 9 + strlen + 1 up to a word
    and rbx, -8
    cmp qword ptr [rbx], 0
    jne install
    mov [rip+quote_sym], rax      # quote is the last entry

    xor edi, edi
    cmp qword ptr [rsp], 1
    je load_program
    mov rsi, [rsp+16]
    xor edx, edx
    call open_file
load_program:
    call load_bytes
    mov r12, rax
    mov rbp, [rax-BYTES]
    shr rbp, 3
    xor r13d, r13d
program_loop:
    call skip
    cmp r13, rbp
    je success
    call read_expr
    push r13
    mov r13d, NIL
    call eval
    pop r13
    jmp program_loop
success:
    xor edi, edi
quit:
    mov eax, 60
    syscall

# Allocation preserves all except rax, r10, r11. r15 is the bump pointer,
# r14 the limit. Across allocation keep only tagged pointers, never interior
# addresses. rbx, rbp, r12 and r13 are roots. Spill any other live Lisp
# values to the stack before calling alloc; scratch registers are not roots.
alloc:
    mov r10, rax
    and r10d, 7
    mov r11, rax
    cmp r10d, BYTES
    jne alloc_words
    shr r11, 3
    add r11, 8
alloc_words:
    and r11, -8
    lea r11, [r15+r11+8]
    cmp r11, r14
    ja full
commit_alloc:
    mov [r15], rax
    lea rax, [r15+r10]
    mov r15, r11
    ret
full:
    sub r11, r15
    push r11
    push r10
    call collect
    pop r10
    pop r11
    add r11, r15
    cmp r11, r14
    ja out_of_memory
    jmp commit_alloc

# Cheney scan. No Lisp calls or allocations between swapping spaces and
# catching up with the free pointer. A negative old header is -new_value.
collect:
    push rbx
    push rbp
    push r12
    push r13
    push rax
    push rcx
    push rdx
    push rsi
    push rdi
    push r8
    push r9
    lea r12, [r14-SPACE]
    mov r15, [rip+spare]
    mov [rip+spare], r12
    mov r13, r15
    lea r9, [r15+SPACE]
    lea rbx, [rip+symbols]
    call forward
    lea rbx, [rip+quote_sym]
    call forward
    lea rbx, [rsp+7*8]            # skip scratch registers
gc_roots:
    cmp rbx, [rip+stack_top]
    je gc_scan
    call forward
    add rbx, 8
    jmp gc_roots
gc_scan:
    cmp r13, r15
    je gc_done
    mov rax, [r13]
    mov ecx, eax
    and ecx, 7
    cmp ecx, BYTES
    jne gc_fields
    shr rax, 3
    and rax, -8
    lea r13, [r13+rax+16]
    jmp gc_scan
gc_fields:
    lea rbx, [r13+8]
    and rax, -8
    lea r13, [rbx+rax]
gc_field:
    cmp rbx, r13
    je gc_scan
    call forward
    add rbx, 8
    jmp gc_field
gc_done:
    mov r14, r9
    pop r9
    pop r8
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rax
    pop r13
    pop r12
    pop rbp
    pop rbx
    ret
forward:
    mov rsi, [rbx]
    cmp rsi, r12
    jb forwarded
    cmp rsi, r14
    jae forwarded
    mov eax, esi
    and eax, 7
    je forwarded                  # fixnum in the address range
    sub rsi, rax
    mov rcx, [rsi]
    test rcx, rcx
    js already_copied
    mov rdi, r15
    add rax, r15
    mov [rbx], rax
    mov rdx, rsi
    mov r8d, ecx
    and r8d, 7
    cmp r8d, BYTES
    jne copy_words
    shr rcx, 3
    add rcx, 8
copy_words:
    shr rcx, 3
    add rcx, 1
    rep movsq
    mov r15, rdi
    neg rax
    mov [rdx], rax
forwarded:
    ret
already_copied:
    neg rcx
    mov [rbx], rcx
    ret

cons:
    push rdi
    push rsi
    mov eax, 16+PAIR
    call alloc
    pop rsi
    pop rdi
    mov [rax+8-PAIR], rdi
    mov [rax+16-PAIR], rsi
    ret

# rsi must point outside the moving heap. Copy rcx bytes.
c_string:
    xor ecx, ecx
c_length:
    cmp byte ptr [rsi+rcx], 0
    je pack
    add rcx, 1
    jmp c_length
pack:
    cmp rcx, SPACE
    jae out_of_memory
    lea rax, [rcx*8+BYTES]
    call alloc
    lea rdi, [rax+8-BYTES]
    rep movsb
    mov byte ptr [rdi], 0
    ret

# Intern a byte object in rax. Each symbol owns its spelling, link and
# global binding. The linked table is a permanent GC root.
intern:
    mov r8, rax
    mov r9, [r8-BYTES]
    mov rax, [rip+symbols]
find_name:
    cmp rax, NIL
    je new_name
    mov rsi, [rax+8-SYM]
    cmp [rsi-BYTES], r9
    jne next_name
    add rsi, 8-BYTES
    lea rdi, [r8+8-BYTES]
    mov rcx, r9
    shr rcx, 3
    repe cmpsb
    je found_name
next_name:
    mov rax, [rax+16-SYM]
    jmp find_name
new_name:
    push r8
    mov eax, 24+SYM
    call alloc
    pop r8
    mov [rax+8-SYM], r8
    mov rcx, [rip+symbols]
    mov [rax+16-SYM], rcx
    mov qword ptr [rax+24-SYM], UNBOUND
    mov [rip+symbols], rax
found_name:
    ret

# Reader: r12 = input byte object, rbp = byte count, r13 = cursor.
skip:
    movzx eax, byte ptr [r12+r13+8-BYTES]
    cmp al, 59                    # ; comment
    je comment
    cmp r13, rbp
    je have_char
    cmp al, 32
    ja have_char
    add r13, 1
    jmp skip
comment:
    add r13, 1
    cmp r13, rbp
    je skip
    cmp byte ptr [r12+r13+8-BYTES], 10
    jne comment
    jmp skip
have_char:
    ret
read_expr:
    call skip
    cmp r13, rbp
    je syntax_error
    add r13, 1
    cmp al, 40
    je read_list
    cmp al, 41
    je syntax_error
    cmp al, 34
    je read_string
    cmp al, 35
    jne maybe_quote
    cmp byte ptr [r12+r13+8-BYTES], 40
    jne atom
    add r13, 1                    # #(a b ...) literal vector
    call read_list
    push rax
    xor edi, edi
count_elements:
    cmp rax, NIL
    je allocate_vector
    mov ecx, eax
    and ecx, 7
    cmp ecx, PAIR
    jne syntax_error
    add rdi, 8
    mov rax, [rax+16-PAIR]
    jmp count_elements
allocate_vector:
    call p_make_vector
    pop rsi
    xor ecx, ecx
fill_vector:
    cmp rsi, NIL
    je atom_return
    mov rdi, [rsi+8-PAIR]
    mov [rax+rcx+8-VEC], rdi
    add rcx, 8
    mov rsi, [rsi+16-PAIR]
    jmp fill_vector
maybe_quote:
    cmp al, 39                    # 'x -> (quote x)
    jne atom
    call read_expr
    mov rdi, rax
    mov esi, NIL
    call cons
    mov rsi, rax
    mov rdi, [rip+quote_sym]
    jmp cons

read_list:
    push rbx
    push NIL                      # head
    mov ebx, NIL                  # last pair
list_loop:
    call skip
    cmp al, 41
    je list_end
    cmp al, 46                    # dot followed by whitespace
    jne list_item
    cmp byte ptr [r12+r13+9-BYTES], 32
    ja list_item
    cmp rbx, NIL
    je syntax_error
    add r13, 1
    call read_expr
    mov [rbx+16-PAIR], rax
    call skip
    cmp al, 41
    jne syntax_error
list_end:
    add r13, 1
    pop rax
    pop rbx
    ret
list_item:
    call read_expr
    mov rdi, rax
    mov esi, NIL
    call cons
    cmp rbx, NIL
    jne list_append
    mov [rsp], rax
    jmp list_next
list_append:
    mov [rbx+16-PAIR], rax
list_next:
    mov rbx, rax
    jmp list_loop

read_string:
    lea rsi, [rip+scratch]
    xor ecx, ecx
string_more:
    call string_byte
    cmp al, 34
    je pack
    cmp al, 92
    jne string_append
    call string_byte
    cmp al, 'n'
    jne not_lf
    mov al, 10
not_lf:
    cmp al, 'r'
    jne not_cr
    mov al, 13
not_cr:
    cmp al, 't'
    jne not_tab
    mov al, 9
not_tab:
    cmp al, 'x'
    jne string_append
    call hex_digit
    shl eax, 4
    mov edx, eax
    call hex_digit
    add eax, edx
string_append:
    mov [rsi+rcx], al
    add rcx, 1
    jmp string_more
hex_digit:
    call string_byte
    sub eax, '0'
    cmp eax, 9
    jbe digit_done
    or eax, 32
    sub eax, 'a'-'0'
    cmp eax, 5
    ja syntax_error
    add eax, 10
digit_done:
    ret
string_byte:
    cmp r13, rbp
    je syntax_error
    movzx eax, byte ptr [r12+r13+8-BYTES]
    add r13, 1
    ret

atom:
    lea r8, [r13-1]
atom_more:
    movzx eax, byte ptr [r12+r13+8-BYTES]
    cmp al, 32
    jbe atom_done
    cmp al, 40
    je atom_done
    cmp al, 41
    je atom_done
    cmp al, 59
    je atom_done
    cmp al, 39
    je atom_done
    cmp al, 34
    je atom_done
    add r13, 1
    jmp atom_more
atom_done:
    mov rcx, r13
    sub rcx, r8
    lea rsi, [r12+r8+8-BYTES]
    cmp rcx, 2
    jne maybe_nil
    mov eax, TRUE
    cmp word ptr [rsi], 0x7423    # #t
    je atom_return
    mov eax, FALSE
    cmp word ptr [rsi], 0x6623    # #f
    je atom_return
maybe_nil:
    cmp rcx, 3
    jne decimal
    cmp word ptr [rsi], 0x696e
    jne decimal
    mov eax, NIL
    cmp byte ptr [rsi+2], 'l'
    je atom_return
decimal:
    xor eax, eax
    xor edx, edx
    cmp byte ptr [rsi], '-'
    jne decimal_loop
    add rdx, 1
    cmp rcx, 1
    je identifier
decimal_loop:
    movzx edi, byte ptr [rsi+rdx]
    sub edi, '0'
    cmp edi, 9
    ja identifier
    lea rax, [rax+rax*4]
    lea rax, [rdi+rax*2]
    add rdx, 1
    cmp rdx, rcx
    jb decimal_loop
    shl rax, 3
    cmp byte ptr [rsi], '-'
    jne atom_return
    neg rax
atom_return:
    ret
identifier:
    lea rax, [rcx*8+BYTES]
    call alloc
    lea rsi, [r12+r8+8-BYTES]
    lea rdi, [rax+8-BYTES]
    rep movsb
    mov byte ptr [rdi], 0
    jmp intern

# eval(rax, environment r13) -> rax. Preserve rbx, rbp, r12, r13.
# Atomic evaluations need no frame. Applications leave evaluated operands
# on the machine stack at rbp-8, rbp-16, ... in left-to-right order.
eval:
    mov ecx, eax
    and ecx, 7
    cmp ecx, PAIR
    je application
    cmp ecx, SYM
    je lookup
    ret
lookup:
    mov rdx, r13
lookup_next:
    cmp rdx, NIL
    je global
    cmp [rdx+16-VEC], rax
    je local
    mov rdx, [rdx+8-VEC]
    jmp lookup_next
local:
    add rdx, 24-VEC
    jmp fetch
global:
    lea rdx, [rax+24-SYM]
fetch:
    mov rax, [rdx]
    cmp rax, UNBOUND
    je unbound
    ret

application:
    push rbx
    push rbp
    push r12
    push r13
    mov rbp, rsp
apply:
    mov r12, [rax+16-PAIR]
    mov rax, [rax+8-PAIR]
    call eval
    mov rbx, rax
    and eax, 7
    cmp eax, FUN
    je arguments
    cmp eax, PRIM
    jne wrong_type
    cmp byte ptr [rbx+8-PRIM], 255
    jne arguments
    jmp [rbx-PRIM]                # special form: r12 holds raw operands
arguments:
    cmp r12, NIL
    je invoke
    call take
    call eval
    push rax
    jmp arguments
invoke:
    mov eax, ebx
    and eax, 7
    cmp eax, FUN
    je enter_closure
    movzx ecx, byte ptr [rbx+8-PRIM]
    lea rax, [rsp+rcx*8]
    cmp rax, rbp
    jne arity_error
    mov rdi, [rbp-8]
    mov rsi, [rbp-16]
    mov rdx, [rbp-24]
    call [rbx-PRIM]
result:
    mov rsp, rbp
    pop r13
    pop r12
    pop rbp
    pop rbx
    ret

enter_closure:
    mov r12, [rbx+8-FUN]
    mov r13, [rbx+24-FUN]
    mov r8, rbp
bind:
    cmp r12, NIL
    je body
    cmp rsp, r8
    je arity_error
    sub r8, 8
    call take
    call check_symbol
    mov rdi, rax
    push rdi
    mov eax, 24+VEC               # lexical binding (parent, name, value)
    call alloc
    pop rdi
    mov [rax+8-VEC], r13
    mov [rax+16-VEC], rdi
    mov rcx, [r8]
    mov [rax+24-VEC], rcx
    mov r13, rax
    jmp bind
body:
    cmp rsp, r8
    jne arity_error
    mov rsp, rbp
    mov r12, [rbx+16-FUN]
form_begin:
    mov eax, NIL
    cmp r12, NIL
    je result
sequence:
    call take
    cmp r12, NIL
    je tail
    call eval
    jmp sequence

form_if:
    call take
    call eval
    mov rbx, rax
    call take
    mov rdi, rax
    call last_arg
    cmp rbx, FALSE
    je tail
    mov rax, rdi
tail:
    mov ecx, eax
    and ecx, 7
    cmp ecx, PAIR
    je apply                      # same frame, even across mutual recursion
    call eval
    jmp result

form_quote:
    call last_arg
    jmp result
form_lambda:
    call take
    call closure
    jmp result
closure:
    cmp r12, NIL
    je arity_error
    mov rdi, rax
    push rdi
    mov eax, 24+FUN
    call alloc
    pop rdi
    mov [rax+8-FUN], rdi
    mov [rax+16-FUN], r12
    mov [rax+24-FUN], r13
    ret
form_define:
    call take
    mov ecx, eax
    and ecx, 7
    cmp ecx, PAIR
    jne def_value
    mov rbx, [rax+8-PAIR]         # (define (f x) body ...)
    mov rax, [rax+16-PAIR]
    call closure
    mov rdi, rax
    mov rax, rbx
    call check_symbol
    mov rax, rdi
    jmp store_global
def_value:
    call check_symbol
    mov rbx, rax
    call last_arg
    call eval
store_global:
    mov [rbx+24-SYM], rax
    jmp result
form_set:
    call take
    call check_symbol
    mov rbx, rax
    call last_arg
    call eval
    mov rdi, rax
    mov rax, rbx
    call lookup
    mov [rdx], rdi
    mov rax, rdi
    jmp result

last_arg:
    call take
    cmp r12, NIL
    jne arity_error
    ret
take:
    mov ecx, r12d
    and ecx, 7
    cmp ecx, PAIR
    jne arity_error
    mov rax, [r12+8-PAIR]
    mov r12, [r12+16-PAIR]
    ret
check_symbol:
    mov ecx, eax
    and ecx, 7
    cmp ecx, SYM
    jne wrong_type
    ret

# Primitive ABI: rdi, rsi, rdx. As in eval, preserve rbx, rbp, r12, r13.
# Fixnum arithmetic wraps modulo 2^61. Division truncates toward zero.
numbers:
    mov rax, rdi
    or rax, rsi
    test al, 7
    jne wrong_type
    mov rax, rdi
    ret
p_add:
    call numbers
    add rax, rsi
    ret
p_sub:
    call numbers
    sub rax, rsi
    ret
p_mul:
    call numbers
    sar rax, 3
    imul rax, rsi
    ret
quot_rem:
    call numbers
    test rsi, rsi
    je zero_divisor
    sar rsi, 3
    sar rax, 3
    cqo
    idiv rsi
    ret
p_div:
    call quot_rem
    shl rax, 3
    ret
p_mod:
    call quot_rem
    lea rax, [rdx*8]
    ret
p_lt:
    call numbers
    cmp rax, rsi
    jl yes
    jmp no
p_null:
    cmp rdi, NIL
    je yes
    jmp no
p_number:
    test edi, 7
    je yes
    jmp no
p_pair:
    and edi, 7
    cmp edi, PAIR
    je yes
    jmp no
p_symbol:
    and edi, 7
    cmp edi, SYM
    je yes
    jmp no
p_bytes:
    and edi, 7
    cmp edi, BYTES
    je yes
    jmp no
p_vector:
    and edi, 7
    cmp edi, VEC
    je yes
    jmp no
p_eq:
    cmp rdi, rsi
    jne no
yes:
    mov eax, TRUE
    ret
no:
    mov eax, FALSE
    ret
check_pair:
    mov ecx, edi
    and ecx, 7
    cmp ecx, PAIR
    jne wrong_type
    ret
p_car:
    call check_pair
    mov rax, [rdi+8-PAIR]
    ret
p_cdr:
    call check_pair
    mov rax, [rdi+16-PAIR]
    ret

p_make_bytes:
    test edi, 7
    jne wrong_type
    cmp rdi, SPACE*8
    jae bounds
    lea rax, [rdi+BYTES]
    call alloc
    mov rcx, rdi
    shr rcx, 3
    add rcx, 1
    lea rdi, [rax+8-BYTES]
    mov rdx, rax
    xor eax, eax
    rep stosb
    mov rax, rdx
    ret
p_make_vector:
    test edi, 7
    jne wrong_type
    cmp rdi, SPACE
    jae bounds
    lea rax, [rdi+VEC]
    call alloc
    mov rcx, rdi
    shr rcx, 3
    lea rdi, [rax+8-VEC]
    mov rdx, rax
    mov eax, NIL
    rep stosq
    mov rax, rdx
    ret
p_length:
    mov ecx, edi
    and ecx, 7
    cmp ecx, BYTES
    je length_ok
    cmp ecx, VEC
    jne wrong_type
length_ok:
    sub rdi, rcx
    mov rax, [rdi]
    and rax, -8
    ret
vec_index:
    mov ecx, edi
    and ecx, 7
    cmp ecx, VEC
    jne wrong_type
    test esi, 7
    jne wrong_type
    lea rcx, [rsi+VEC]
    cmp rcx, [rdi-VEC]
    jae bounds
    ret
p_vref:
    call vec_index
    mov rax, [rdi+rsi+8-VEC]
    ret
p_vset:
    call vec_index
    mov [rdi+rsi+8-VEC], rdx
    mov rax, rdx
    ret
check_bytes:
    mov ecx, edi
    and ecx, 7
    cmp ecx, BYTES
    jne wrong_type
    ret
byte_index:
    call check_bytes
    test esi, 7
    jne wrong_type
    lea rcx, [rsi+BYTES]
    cmp rcx, [rdi-BYTES]
    jae bounds
    shr rsi, 3
    ret
p_bref:
    call byte_index
    movzx eax, byte ptr [rdi+rsi+8-BYTES]
    shl rax, 3
    ret
p_bset:
    call byte_index
    test edx, 7
    jne wrong_type
    cmp rdx, 255*8
    ja bounds
    mov rax, rdx
    shr rdx, 3
    mov [rdi+rsi+8-BYTES], dl
    ret

p_gc:
    call collect
    jmp yes
p_read:
    call check_bytes
    push r12
    push r13
    push rbp
    mov r12, rdi
    xor r13d, r13d
    mov rbp, [rdi-BYTES]
    shr rbp, 3
    call read_expr
    pop rbp
    pop r13
    pop r12
    ret
p_argv:
    test edi, 7
    jne wrong_type
    mov rcx, [rip+stack_top]
    mov rax, [rcx]
    sub rax, 1
    mov rdx, rdi
    shr rdx, 3
    cmp rdx, rax
    jae no
    mov rsi, [rcx+rdi+16]
    jmp c_string

# Open relative to AT_FDCWD. Do not silently truncate paths at interior NULs.
path:
    call check_bytes
    mov rcx, [rdi-BYTES]
    shr rcx, 3
    lea rsi, [rdi+8-BYTES]
    xor edx, edx
path_loop:
    cmp rdx, rcx
    je path_done
    cmp byte ptr [rsi+rdx], 0
    je io_error
    add rdx, 1
    jmp path_loop
path_done:
    xor edx, edx
    ret
open_file:
    mov eax, 257
    mov rdi, -100
    mov r10d, 0755
    syscall
    cmp rax, -4
    je open_file
    test rax, rax
    js io_error
    mov rdi, rax
    ret
close_file:
    mov eax, 3
    syscall
    test rax, rax
    js io_error
    ret
p_read_file:
    call path
    call open_file
load_bytes:
    xor r8d, r8d
read_more:
    lea rsi, [rip+scratch]
    add rsi, r8
    mov edx, SPACE
    sub rdx, r8
    xor eax, eax
    syscall
    cmp rax, -4
    je read_more
    test rax, rax
    js io_error
    je read_done
    add r8, rax
    cmp r8, SPACE
    jae out_of_memory
    jmp read_more
read_done:
    call close_file
    mov rcx, r8
    lea rsi, [rip+scratch]
    jmp pack
p_write_file:
    mov r8, rsi
    call path
    mov rdi, r8
    call check_bytes
    mov edx, 577                  # WRONLY | CREAT | TRUNC
    call open_file
    mov rdx, [r8-BYTES]
    shr rdx, 3
    lea rsi, [r8+8-BYTES]
    call write_all
    call close_file
    jmp yes
p_emit:
    test edi, 7
    jne wrong_type
    cmp rdi, 255*8
    ja bounds
    mov rax, rdi
    shr eax, 3
    call putc
    jmp yes
putc:
    push rax
    mov rsi, rsp
    mov edx, 1
    call stdout
    pop rax
    ret
stdout:
    mov edi, 1
write_all:
    test rdx, rdx
    je written
    mov eax, 1
    syscall
    cmp rax, -4
    je write_all
    test rax, rax
    jle io_error
    add rsi, rax
    sub rdx, rax
    jmp write_all
written:
    ret

p_print:
    mov rax, rdi
    call show
    mov eax, 10
    call putc
    mov eax, NIL
    ret
show:
    mov ecx, eax
    and ecx, 7
    je show_number
    cmp ecx, PAIR
    je show_list
    cmp ecx, SYM
    je show_name
    cmp ecx, BYTES
    je show_string
    cmp ecx, VEC
    je show_vector
    lea rsi, [rip+procedure]
    cmp ecx, PRIM
    jbe show_literal
    lea rsi, [rip+empty_list]
    cmp eax, NIL
    je show_literal
    lea rsi, [rip+true_text]
    cmp eax, TRUE
    je show_literal
    lea rsi, [rip+false_text]
show_literal:
    xor edx, edx
literal_length:
    cmp byte ptr [rsi+rdx], 0
    je stdout
    add rdx, 1
    jmp literal_length
show_name:
    mov rax, [rax+8-SYM]
    mov rdx, [rax-BYTES]
    shr rdx, 3
    lea rsi, [rax+8-BYTES]
    jmp stdout
show_number:
    sar rax, 3
    mov r8, rax
    jns digits
    neg rax
digits:
    sub rsp, 32
    lea rsi, [rsp+32]
    mov ecx, 10
digit_loop:
    xor edx, edx
    div rcx
    add dl, '0'
    sub rsi, 1
    mov [rsi], dl
    test rax, rax
    jne digit_loop
    test r8, r8
    jns digits_done
    sub rsi, 1
    mov byte ptr [rsi], '-'
digits_done:
    lea rdx, [rsp+32]
    sub rdx, rsi
    call stdout
    add rsp, 32
    ret
show_list:
    push rbx
    mov rbx, rax
    mov eax, 40
    call putc
show_item:
    mov rax, [rbx+8-PAIR]
    call show
    mov rbx, [rbx+16-PAIR]
    cmp rbx, NIL
    je show_end
    mov eax, 32
    call putc
    mov eax, ebx
    and eax, 7
    cmp eax, PAIR
    je show_item
    mov eax, 46
    call putc
    mov eax, 32
    call putc
    mov rax, rbx
    call show
show_end:
    pop rbx
    mov eax, 41
    jmp putc
show_vector:
    # No allocation during printing. Temporarily mark visiting vectors.
    lea rsi, [rip+cycle_text]
    cmp qword ptr [rax-VEC], 0
    jl show_literal
    push rbx
    push rbp
    mov rbx, rax
    neg qword ptr [rbx-VEC]
    mov eax, 35
    call putc
    mov eax, 40
    call putc
    xor ebp, ebp
show_elements:
    mov rax, [rbx-VEC]
    neg rax
    sub rax, VEC
    cmp rbp, rax
    je elements_end
    test rbp, rbp
    je first_element
    mov eax, 32
    call putc
first_element:
    mov rax, [rbx+rbp+8-VEC]
    call show
    add rbp, 8
    jmp show_elements
elements_end:
    neg qword ptr [rbx-VEC]
    pop rbp
    jmp show_end
show_string:
    push rbx
    push rbp
    mov rbx, rax
    mov eax, 34
    call putc
    xor ebp, ebp
show_char:
    mov rcx, [rbx-BYTES]
    shr rcx, 3
    cmp rbp, rcx
    je string_end
    movzx r8d, byte ptr [rbx+rbp+8-BYTES]
    add rbp, 1
    cmp r8d, 32
    jb escape_byte
    cmp r8d, 126
    ja escape_byte
    cmp r8d, 34
    je escape_char
    cmp r8d, 92
    jne plain_char
escape_char:
    mov eax, 92
    call putc
plain_char:
    mov eax, r8d
    call putc
    jmp show_char
escape_byte:
    mov eax, 92
    call putc
    mov eax, 'x'
    call putc
    lea r9, [rip+hex_digits]
    mov eax, r8d
    shr eax, 4
    mov al, [r9+rax]
    call putc
    and r8d, 15
    mov al, [r9+r8]
    call putc
    jmp show_char
string_end:
    pop rbp
    pop rbx
    mov eax, 34
    jmp putc

.macro failure label, text
\label:
    lea rsi, [rip+msg_\label]
    mov edx, end_\label - msg_\label
    jmp fail
msg_\label: .ascii "lisp0: \text\n"
end_\label:
.endm
failure wrong_type, "wrong type"
failure arity_error, "wrong arity"
failure syntax_error, "bad syntax"
failure zero_divisor, "division by zero"
failure unbound, "unbound variable"
failure io_error, "I/O error"
failure bounds, "out of bounds"
failure out_of_memory, "out of memory"
fail:
    mov eax, 1
    mov edi, 2
    syscall
    mov edi, 1
    jmp quit

.section .rodata
procedure: .asciz "#<procedure>"
cycle_text: .asciz "#<cycle>"
true_text: .asciz "#t"
false_text: .asciz "#f"
empty_list: .asciz "()"
hex_digits: .ascii "0123456789abcdef"

# Primitive value = tagged pointer to aligned (code, arity, name) record.
.macro primitive name, arity, code
    .quad \code
    .byte \arity
    .asciz "\name"
    .balign 8
.endm
.balign 8
primitives:
    primitive "+", 2, p_add
    primitive "-", 2, p_sub
    primitive "*", 2, p_mul
    primitive "/", 2, p_div
    primitive "%", 2, p_mod
    primitive "<", 2, p_lt
    primitive "=", 2, p_eq
    primitive "null?", 1, p_null
    primitive "pair?", 1, p_pair
    primitive "number?", 1, p_number
    primitive "symbol?", 1, p_symbol
    primitive "bytes?", 1, p_bytes
    primitive "vector?", 1, p_vector
    primitive "cons", 2, cons
    primitive "car", 1, p_car
    primitive "cdr", 1, p_cdr
    primitive "vector", 1, p_make_vector
    primitive "vector-ref", 2, p_vref
    primitive "vector-set!", 3, p_vset
    primitive "make-bytes", 1, p_make_bytes
    primitive "bytes-ref", 2, p_bref
    primitive "bytes-set!", 3, p_bset
    primitive "length", 1, p_length
    primitive "gc", 0, p_gc
    primitive "read", 1, p_read
    primitive "print", 1, p_print
    primitive "emit-byte", 1, p_emit
    primitive "read-file", 1, p_read_file
    primitive "write-file", 2, p_write_file
    primitive "argv", 1, p_argv
    primitive "define", 255, form_define
    primitive "set!", 255, form_set
    primitive "lambda", 255, form_lambda
    primitive "if", 255, form_if
    primitive "begin", 255, form_begin
    primitive "quote", 255, form_quote
    .quad 0
