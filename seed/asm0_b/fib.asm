# Read n in [0,93] as decimal or 0x hex. Print its Fibonacci number in decimal and hex.
# Cross-check against the recursive definition for small inputs.
sub rsp, 128
mov rsi, rsp
call read_n
mov r12, rax
call iterative
mov r13, rax
cmp r12, 28
jg format
mov rax, r12
call recursive
cmp rax, r13
jne mismatch

# Build a line from right to left, using the stack as a byte buffer.
:format
mov rdi, rsp
add rdi, 127
mov rax, 10
movb [rdi], rax
mov rax, 41
movb [rdi-1], rax
sub rdi, 1
mov rax, r13
call hexadecimal
mov rax, 120
movb [rdi-1], rax
mov rax, 48
movb [rdi-2], rax
mov rax, 40
movb [rdi-3], rax
mov rax, 32
movb [rdi-4], rax
sub rdi, 4
mov rax, r13
call decimal
mov rax, 32
movb [rdi-1], rax
movb [rdi-3], rax
mov rax, 61
movb [rdi-2], rax
mov rax, 41
movb [rdi-4], rax
sub rdi, 4
mov rax, r12
call decimal
lea rsi, prefix
mov rax, [rsi]
movb [rdi-4], rax
shr rax, 8
movb [rdi-3], rax
shr rax, 8
movb [rdi-2], rax
shr rax, 8
movb [rdi-1], rax
sub rdi, 4
mov rsi, rdi
mov rdi, 1
mov rdx, rsp
add rdx, 128
sub rdx, rsi
call write_all
xor rdi, rdi
:exit
mov rax, 60
syscall

# Read until LF or EOF. R8 = accumulated value, R9 = digit count.
:read_n
xor r8, r8
xor r9, r9
mov r14, 10
xor rdi, rdi
mov rdx, 1
:read_byte
xor rax, rax
syscall
cmp rax, -4
je read_byte
cmp rax, 0
jl io_error
je end_line
movb rax, [rsi]
cmp rax, 10
je end_line
cmp rax, 120
je hex_prefix
cmp rax, 88
je hex_prefix
cmp r14, 16
je read_hex
sub rax, 48
cmp rax, 9
ja invalid
mov r10, r8
shl r8, 3
shl r10, 1
add r8, r10
:accumulate
add r8, rax
cmp r8, 93
jg invalid
add r9, 1
jmp read_byte
# Base changes only immediately after a single initial zero.
:hex_prefix
cmp r9, 1
jne invalid
cmp r8, 0
jne invalid
cmp r14, 10
jne invalid
mov r14, 16
xor r9, r9
jmp read_byte
:read_hex
cmp rax, 57
jle hex_numeric
or rax, 32
cmp rax, 97
jl invalid
cmp rax, 102
jg invalid
sub rax, 39
:hex_numeric
sub rax, 48
jl invalid
shl r8, 4
jmp accumulate
:end_line
cmp r9, 0
je invalid
mov rax, r8
ret

# Fibonacci: RAX is both the argument and the return value.
:iterative
mov rcx, rax
xor rax, rax
mov rdx, 1
cmp rcx, 0
je done
:step
mov rbx, rdx
add rdx, rax
mov rax, rbx
sub rcx, 1
jne step
:done
ret

:recursive
cmp rax, 2
jl done
push rax
sub rax, 1
call recursive
pop rcx
push rax
mov rax, rcx
sub rax, 2
call recursive
pop rcx
add rax, rcx
ret

# Convert one unsigned 64-bit number into the buffer before RDI.
:decimal
call divmod10
add rdx, 48
sub rdi, 1
movb [rdi], rdx
cmp rax, 0
jne decimal
ret

# Shift dividend out of RAX and quotient in, remainder in RDX.
:divmod10
mov rcx, 64
xor rdx, rdx
:divide
mov rbx, rax
shr rbx, 63
shl rdx, 1
or rdx, rbx
shl rax, 1
cmp rdx, 10
jb next_bit
sub rdx, 10
or rax, 1
:next_bit
sub rcx, 1
jne divide
ret

:hexadecimal
lea r8, digits
:hex_digit
mov rbx, rax
and rbx, 15
add rbx, r8
movb rdx, [rbx]
sub rdi, 1
movb [rdi], rdx
shr rax, 4
jne hex_digit
ret

# Retry interrupted or partial writes; exit nonzero on I/O error.
:write_all
mov rax, 1
syscall
cmp rax, -4
je write_all
cmp rax, 0
jle io_error
add rsi, rax
sub rdx, rax
jne write_all
ret

:invalid
lea rsi, usage
lea rdx, bug
sub rdx, rsi
mov rdi, 2
call write_all
mov rdi, 2
jmp exit
:mismatch
lea rsi, bug
lea rdx, end
sub rdx, rsi
mov rdi, 2
call write_all
mov rdi, 3
jmp exit
:io_error
mov rdi, 1
jmp exit

:prefix "fib("
:digits "0123456789abcdef"
:usage "expected 0..93" db 10
:bug "mismatch" db 10
:end
