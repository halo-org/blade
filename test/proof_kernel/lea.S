/* SysV x86-64: rdi -> rax, no flag changes, no memory accesses. */
.text
.globl lea_scaled, lea_pair, scaled_bytes, pair_bytes
.type lea_scaled,@function
lea_scaled:
scaled_bytes:
    lea (,%rdi,2), %rax
    ret
.size lea_scaled, .-lea_scaled
.type lea_pair,@function
lea_pair:
pair_bytes:
    lea (%rdi,%rdi), %rax
    ret
.size lea_pair, .-lea_pair
.section .note.GNU-stack,"",@progbits
