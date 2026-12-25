.intel_syntax noprefix
# Lisp0 B: static x86-64 Linux bytecode compiler and interpreter.
# Even words are signed fixnums (x2). Small odds are immediates; larger
# odds point one byte past an aligned object header (count << 8 | kind).
.equ NIL, 1
.equ FALSE, 3
.equ TRUE, 5
.equ UNBOUND, 7
.equ PAIR, 2
.equ SYMBOL, 4
.equ BYTES, 6
.equ VECTOR, 8
.equ CLOSURE, 10
.equ PAY, 7
.equ FIRST_PTR, 512
.ifndef HEAP
.equ HEAP, 4194304
.endif
.equ INPUT, 4194304

.bss
.balign 8
args:       .skip 8
argc:       .skip 8
guard:      .skip 8
active:     .skip 8
spare:      .skip 8
limit:      .skip 8
buckets:    .skip 256*8
# The reader and compiler build permanent objects once, before running.
symbol_top: .skip 8
arena_cap:  .skip 8
symbols:    .skip 4194304
arena:      .skip 12582912
arena_end:
code:       .skip 8388608
code_end:
values:     .skip 2097152
stack_end:
input:      .skip INPUT + 1
number:     .skip 32

# One table defines the instruction set, arities and initial bindings.
.macro opcode name, argc=0, text
    .equ OP_\name, (. - dispatch) / 8
    .quad do_\name
    .pushsection .rodata.arity,"a"
    .byte \argc
    .popsection
    .ifnc "\text",""
    .pushsection .rodata.builtins,"a"
    .byte OP_\name
    .asciz "\text"
    .popsection
    .endif
.endm
.section .rodata.arity,"a"
arity:
.section .rodata.builtins,"a"
builtins:
.section .rodata,"a"
.balign 8
dispatch:
    opcode end
    opcode const
    opcode get
    opcode put
    opcode local
    opcode outer
    opcode lambda
    opcode pop
    opcode jmp
    opcode jf
    opcode call
    opcode tail
    opcode ret
    opcode add, 2, +
    opcode sub, 2, -
    opcode mul, 2, *
    opcode div, 2, /
    opcode mod, 2, %
    opcode lt, 2, <
    opcode equal, 2, =
    opcode cons, 2, cons
    opcode car, 1, car
    opcode cdr, 1, cdr
    opcode null, 1, null?
    opcode pair, 1, pair?
    opcode number, 1, number?
    opcode symbol, 1, symbol?
    opcode is_bytes, 1, bytes?
    opcode is_vector, 1, vector?
    opcode vector, 1, vector
    opcode vref, 2, vector-ref
    opcode vset, 3, vector-set!
    opcode bytes, 1, make-bytes
    opcode bref, 2, bytes-ref
    opcode bset, 3, bytes-set!
    opcode length, 1, length
    opcode read, 1, read-file
    opcode write, 2, write-file
    opcode argv, 1, argv
    opcode print, 1, print
    opcode parse, 1, read
    opcode emit, 1, emit-byte
    opcode gc, 0, gc
.equ PRIM_MIN, OP_add * 2 + 1
.equ FORM_MIN, (. - dispatch) / 4 + 1
.section .rodata.builtins,"a"
    .byte OP_equal
    .asciz "eq?"
.macro form name
    .equ F_\name, 2 * form_no + 1
    .byte form_no
    .asciz "\name"
    .set form_no, form_no + 1
.endm
.set form_no, (FORM_MIN - 1) / 2
    form quote
    form define
    form if
    form begin
    form lambda
    .byte 0

.text
.global _start
_start:
    mov rax, [rsp]
    dec rax
    jz usage
    mov [argc], rax
    lea rdi, [rsp+16]
    mov [args], rdi
    lea rax, [rsp-2097152]
    mov [guard], rax
    mov rdi, [rdi]
    call read_path
    mov edi, offset input
    xor eax, eax
    test rcx, rcx
    jz .Linit_table
    repne scasb                      # source cannot contain embedded NULs
    je syntax
.Linit_table:
    # Intern builtins with immutable primitive or special form tags.
    mov qword ptr [symbol_top], offset symbols
    mov qword ptr [arena_cap], offset arena_end
    mov ebx, offset arena
    mov esi, offset builtins
.Linit:
    movzx ebp, byte ptr [rsi]
    inc rsi
    test ebp, ebp
    jz .Lcompile
    mov rdi, rsi
    call strlen
    lea rsi, [rdi+rcx+1]
    call intern
    lea rdx, [rbp*2+1]
    mov [rax+PAY], rdx
    cmp edx, F_quote
    jne .Linit
    mov [quote_sym], rax
    jmp .Linit
.Lcompile:
    xor ebp, ebp
    mov esi, offset input
    mov r15d, offset code
.Lform:
    call skip
    cmp byte ptr [rsi], 0
    je .Lrun
    call read_expr
    push rsi
    xor edx, edx
    call compile
    pop rsi
    mov byte ptr [r15], OP_pop
    inc r15
    jmp .Lform
.Lrun:
    mov byte ptr [r15], OP_end
    mov eax, 9                      # mmap two semispaces
    xor edi, edi
    mov esi, 2 * HEAP
    mov edx, 3
    mov r10d, 34
    mov r8, -1
    xor r9d, r9d
    syscall
    test rax, rax
    js oom
    mov r12, rax
    mov [active], rax
    add rax, HEAP
    mov [spare], rax
    mov [limit], rax
    mov r14d, offset values
    mov qword ptr [r14], NIL
    lea r13, [r14+8]
    mov r15d, offset code
    jmp next

do_end:
    xor edi, edi
    jmp exit
.macro fatal name, msg
\name:
    .pushsection .rodata
.Lmsg\@: .ascii "lisp0: \msg\n"
    .equ .Llen\@, . - .Lmsg\@
    .popsection
    mov esi, offset .Lmsg\@
    mov edx, .Llen\@
    jmp error
.endm
fatal usage, "need program path"
fatal syntax, "invalid syntax"
fatal type_error, "wrong type"
fatal arity_error, "wrong arity"
fatal unbound, "undefined symbol"
fatal bounds, "index or size out of bounds"
fatal arithmetic, "arithmetic error"
fatal io_error, "file error"
fatal full, "source or program too large"
fatal stack_error, "stack limit"
fatal oom, "heap exhausted"
error:
    mov edi, 2
    mov eax, 1
    syscall
    mov edi, 1
exit:
    mov eax, 60
    syscall

# Branch on non-object or wrong kind without dereferencing immediates.
.macro unless_kind reg, kind, label
    test \reg, 1
    jz \label
    cmp \reg, FIRST_PTR
    jb \label
    cmp byte ptr [\reg-1], \kind
    jne \label
.endm

.include "reader.s"
.include "compiler.s"
.include "heap.s"
.include "vm.s"
.include "io.s"
