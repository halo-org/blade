# Lisp0: x86-64 Linux. Assemble on stdin with bootstrap/assembler/asm0.hex.
# Local two-byte branches carry their mnemonic and label in a rel8
# annotation. After edits check both bytes with the verify_seed suite.
# Use mod=00 for indirect operands that need no displacement. Byte
# loads zero-extend into 32 bits, which clears the high half too.
# Pointers within the fixed arenas and their bounded offsets fit in
# 32 bits. NIL tests need only the low 32 bits: even fixnums cannot
# match, and all odd tags and pointers fit. Keep stack pointers, Lisp
# values and unchecked allocation requests intact.
# Even words encode signed fixnums (x2). Immediate odds: nil=1, false=3,
# true=5, unbound=7, then tagged opcodes. Other odds point one byte past
# an aligned header (count << 8 | kind): pair=2 symbol=4 bytes=6 vector=8
# closure=10 box=12. Payload starts at +7. Heap addresses may move at allocation.
#
# asm0 produces a single RX segment. Allocate zeroed RW storage separately:
# 0x800000 globals, 0x800060 dispatch, 0x800300 arities,
# 0x801000 buckets, 0x821000 builtin names then digits,
# 0x900000 symbols, 0xd00000 static ASTs, 0x1900000 code, 0x2100000 values,
# 0x2300000 input, 0x2800000 and 0x4800000 heap semispaces.
# R10, the context base, separates odd immediates from object pointers.
# Every object lies above it. Refuse a relocated mapping. As in asm0,
# Linux static entry clears RAX, RDX, R10 and R9 (the mapping offset).
# MAP_ANONYMOUS ignores the file descriptor in R8.
    db 0xb0 db 9  # mov al, 9
    mov rdi, 0x800000
    mov rsi, 0x6000000
    db 0xb2 db 3  # mov dl, 3
    db 0x41 db 0xb2 db 34  # mov r10b, 34
    syscall
    cmp rax, rdi
    jne oom
    db 0x4c db 0x8d db 0x50 db 96  # lea r10,[rax+96]
# Initialize the low half of the zeroed word at RAX+80 (R10-16).
    db 0xc7 db 0x40 db 80 dd 33554432  # bytes per semispace

# Each primitive opcode indexes both a handler address and an arity.
# Each table entry is the unsigned distance back to its handler.
# Both addresses and the iteration count fit in 32 bits. Decode once
# for direct VM dispatch.
    lea rsi, handler_table
    mov rdi, r10
    db 0x6a db 73  # push 73
    pop rcx
:install_dispatch
    db 0x0f db 0xb7 db 0x16  # movzx edx, word [rsi]
    db 0x89 db 0xf0  # mov eax, esi
    db 0x29 db 0xd0  # sub eax, edx
    db 0x83 db 0xc6 db 2  # add esi,2
    db 0x48 db 0xab  # stosq
    db 0xff db 0xc9  # dec ecx
    db 0x75 db 240  # rel8 jne install_dispatch

:_start
# Keep the initial stack pointer for argv. Discount the executable
# in place. Linux supplies a positive int in a zero-extended slot.
# The original stack pointer also anchors the native stack guard.
    push rsp
    pop rax
    mov [r10-96], rax  # initial stack
    mov rdi, [rax+16]
    db 0xff db 8  # dec dword [rax] (omit executable)
    db 0x74 db 64  # rel8 je usage
    db 0x48 db 0x2d dd 2097152  # sub rax,2097152 (guard size)
    mov [r10-80], rax  # guard
    call read_path
    push rdi  # keep the source base across builtin installation
    db 0x31 db 0xc0  # xor eax, eax
    db 0x3c db 1  # cmp al,1 (clear ZF for an empty file)
    db 0xf2 db 0xae  # repne scasb  # source cannot contain embedded NULs
    je syntax
# Intern builtins with immutable primitive or special form tags.
# These two arena pointers occupy fresh zeroed words.
    db 0x41 db 0xc6 db 0x42 db 0xd2 db 0x90  # mov byte [r10-46],0x90 (symbols)
    db 0x66 db 0x41 db 0xc7 db 0x42 db 0xda db 0x90 db 1  # mov word [r10-38],0x190 (arena_end)
# R15 indexes the 26 exceptions before the builtin alphabet. The
# last one ends the stream and leaves R15 zero (no top-level slots).
    lea rbx, builtins
    db 0x6a db 230  # push -26
    pop r15
    db 0x8d db 0x73 db 9  # lea esi,[rbx+9]
    db 0x6a db 13  # push 13
    pop rbp
# Copy names into the digits buffer. Intern copies each name before
# the next one overwrites it. A leading count reuses a prefix.
:Linit
    mov rdi, 0x821000
    db 0xeb db 27  # rel8 jmp Lbuiltin_name

:usage
    call fatal
    "need program path" db 10 db 0

:Lletter
    db 0x04 db 87  # add al,87 (first letter minus first code)
:Lcopy_letter
    db 0xaa  # stosb
# SCASB exhausted RCX. CL is the bit offset in the current byte.
# Advance five bits: subtract three modulo eight, stepping to the
# next byte only when SUB clears CF. The final unaligned load may
# include bytes of handler_table; the mask discards them.
:Lbuiltin_name
    db 0x8b db 6  # mov eax,[rsi]
    db 0xd3 db 0xe8  # shr eax,cl
    db 0x80 db 0xe9 db 3  # sub cl,3
    db 0x83 db 0xde db 255  # sbb esi,-1
    db 0x80 db 0xe1 db 7  # and cl,7
    db 0x83 db 0xe0 db 31  # and eax,31
# The nine table entries use codes 0..8. Code 9 takes the next
# exception. Higher codes map directly onto ASCII letters.
    db 0x3c db 9  # cmp al,9
    db 0x77 db 233  # rel8 ja Lletter
    db 0x72 db 6  # rel8 jb Llookup
    mov rax, r15
    inc r15
:Llookup
    db 0x0f db 0xb6 db 4 db 3  # movzx eax,byte [rbx+rax]
# Signed JGE accepts ASCII. Of the remaining values, only opcode
# resets (high bit set) are at least 32 unsigned.
    db 0x3c db 32  # cmp al,32
    db 0x7d db 219  # rel8 jge Lcopy_letter
    db 0x73 db 37  # rel8 jae Lalias
    db 0x3c db 5  # cmp al,5
    db 0x72 db 4  # rel8 jb Larity
    db 0x09 db 0xc7  # or edi,eax (skip shared prefix)
    db 0xeb db 210  # rel8 jmp Lbuiltin_name
:Larity
    db 0x88 db 0x85 dd 0x800300  # mov byte [arities+rbp],al
# The scratch buffer is 256-byte aligned, so DIL holds the length.
    push rcx  # stream bit offset
    db 0x40 db 0x88 db 0xf9  # mov cl,dil
    db 0x29 db 0xcf  # sub edi,ecx (rewind by the length)
    call intern
    pop rcx
    db 0x8d db 0x54 db 0x2d db 0x01  # lea edx,[rbp+rbp+1]
    db 0xff db 0xc5  # inc ebp
    db 0x88 db 0x50 db 7  # mov [rax+7],dl (replace UNBOUND)
    db 0xeb db 147  # rel8 jmp Linit
:Lalias
    db 0x24 db 127  # and al,127
    db 0x95  # xchg eax,ebp (zero terminator clears scope)
    db 0x75 db 142  # rel8 jne Linit
:Lcompile
    mov rbx, 0xd00000  # arena
    mov rdi, [r10-40]  # code starts at the static arena limit
    pop rsi  # input
:Lform
    call skip  # ZF set only at end of input
    db 0x74 db 17  # rel8 je Lrun
    push rdi
    call read_ready
    pop rdi
    call operand  # restores the source cursor in RSI
    db 0xb0 db 7  # mov al, OP_pop
    db 0xaa  # stosb
    db 0xeb db 232  # rel8 jmp Lform
:Lrun
    # The next byte in the zeroed code arena is already OP_end.
    mov [r10-24], rbx  # arena_top
    mov r12, 0x2800000  # heap follows the input scratch
    mov [r10-64], r12  # first arena to activate
# Save the code start before reusing the static arena limit. From
# now on the reader and the allocator share the active heap limit.
    mov r15, [r10-40]
    call flip_spaces
    mov r14, 0x2100000  # values
    db 0x41 db 0xc6 db 6 db 1  # NIL in the zeroed first slot
    db 0x4d db 0x8d db 0x6e db 8  # lea r13,[r14+8]
    jmp resume_dispatch

:do_end
    db 0x31 db 0xff  # xor edi,edi
    db 0xeb db 34  # rel8 jmp exit
# A failing call never returns. Its return address points at the message.
:fatal
    db 0x6a db 2  # push 2 (stderr)
    pop rdi
    lea rsi, prefix
    db 0x6a db 7  # push 7 (prefix length)
    pop rdx
    db 0x6a db 1  # push SYS_write
    pop rax
    syscall
    pop rsi
# The prefix write leaves RDX at 7. Start checking at offset 8
# because every diagnostic has at least eight bytes before its NUL.
:message_more
    db 0xff db 0xc2  # inc edx
    db 0x80 db 0x3c db 0x16 db 0  # cmp byte [rsi+rdx],0
    db 0x75 db 248  # rel8 jne message_more
:error
# The prefix write left RDI at stderr.
    db 0x6a db 1  # push 1
    pop rax
    syscall
:exit_error
# Both the fatal path and Lisp error arrive with the stderr descriptor.
    db 0xff db 0xcf  # dec edi (exit status 1)
:exit
    db 0x6a db 60  # push 60
    pop rax
    syscall

# Return the first non-space, non-comment byte in EAX and advance
# past it. ZF is set only when that byte is the NUL terminator.
:skip
    db 0x31 db 0xc0  # xor eax,eax
:Lmore
    db 0xac  # lodsb
    db 0x84 db 0xc0  # test al,al
    db 0x74 db 17  # rel8 je token
    db 0x3c db 32  # cmp al,32
    db 0x76 db 247  # rel8 jbe Lmore
    db 0x3c db 59  # cmp al,59
    db 0x75 db 9  # rel8 jne token
:Lcomment
    db 0xac  # lodsb
    db 0x3c db 10  # cmp al,10
    db 0x74 db 238  # rel8 je Lmore
    db 0x84 db 0xc0  # test al,al
    db 0x75 db 247  # rel8 jne Lcomment
:token
    ret

# Allocate a bytevector and restore the count in RCX. File input,
# names and argv fit in 24 bits. A slice cannot exceed its source,
# which must also leave room for a header in the arena.
# Pass an address for a nonmoving source, or a slice offset, in RDI.
# Pop it into RSI for the copy after a possible collection.
:alloc_bytes
    push rcx
    db 0x91  # xchg eax,ecx
    db 0xc1 db 0xe0 db 8  # shl eax,8 (length below 16 MiB)
    db 0xb0 db 6  # mov al, BYTES
    push rdi
    call alloc
    pop rsi
    pop rcx
    ret

# Intern [rdi, rdi+rcx). Symbol payload: global cell, chain, name.
# Only the global cell can contain a pointer into the moving heap.
:intern
    push rbp
    push rsi
# The name ends at rdi+rcx. For <=8 bytes, load the last word and
# shift off its prefix. Every source has at least eight mapped bytes
# before it (a bytevector header, input scratch or builtin name buffer).
# A new symbol's padded tail is zero, so short matches take one compare.
    db 0x89 db 0xcd  # mov ebp, ecx
    db 0x48 db 0x8b db 0x44 db 0x0f db 0xf8  # mov rax,[rdi+rcx-8]
    db 0x83 db 0xf9 db 8  # cmp ecx, 8
    db 0x77 db 10  # rel8 ja long_name
    db 0x6b db 0xc9 db 248  # imul ecx,ecx,-8 (shift count modulo 64)
    db 0x48 db 0xd3 db 0xe8  # shr rax,cl
    push rax
    pop rsi
    db 0xeb db 6  # rel8 jmp Lhash
:long_name
# Mix the first and last words for the bucket. A bucket hit still
# requires a length check and a full byte comparison at long_match.
    db 0x48 db 0x8b db 0x37  # mov rsi,[rdi]
    add rax, rsi
:Lhash
    mov rdx, 0x9e3779b97f4a7c15
    db 0x48 db 0xf7 db 0xe2  # mul rdx (only the low 64 bits are used)
    shr rax, 50  # 16384 eight-byte buckets end at 0x821000
    db 0x8d db 0x14 db 0xc5 dd 0x801000  # lea edx,[rax*8+buckets]
# RDX points at the current link, initially the bucket itself. Insert
# at the first null link. New records have a zeroed link of their own,
# so existing entries stay in order and no relinking is needed.
:Lfind
    db 0x8b db 2  # mov eax,[rdx]
    db 0x85 db 0xc0  # test eax, eax
    db 0x74 db 33  # rel8 je Lintern
    db 0x3b db 0x28  # cmp ebp,[rax] (length above the tag)
    db 0x75 db 24  # rel8 jne Lchain
    cmp rsi, [rax+23]
    db 0x75 db 18  # rel8 jne Lchain
    db 0x89 db 0xe9  # mov ecx,ebp
# The first word matched. Compare full words from the end until none
# remain. The final comparison can overlap the first word, but every
# load stays within the name.
:long_match
    db 0x83 db 0xe9 db 8  # sub ecx,8
    db 0x76 db 62  # rel8 jbe Lfound
    db 0x4c db 0x8b db 0x04 db 0x0f  # mov r8,[rdi+rcx]
    db 0x4c db 0x3b db 0x44 db 8 db 23  # cmp r8,[rax+rcx+23]
    db 0x74 db 240  # rel8 je long_match
:Lchain
    db 0x8d db 0x50 db 15  # lea edx,[rax+15] (next link)
    db 0xeb db 217  # rel8 jmp Lfind
:Lintern
    mov rax, [r10-48]  # symbol_top
    db 0x89 db 0xfe  # mov esi,edi
    db 0x8d db 0x78 db 0x18  # lea edi,[rax+24]
    db 0xff db 0xc0  # inc eax
    db 0x8d db 0x4c db 0x2f db 8  # lea ecx,[rdi+rbp+8]
    db 0x83 db 0xe1 db 0xf8  # and ecx,-8
    db 0x81 db 0xf9 dd 0xd00000  # cmp ecx,0xd00000
    db 0x77 db 116  # rel8 ja full
    mov [r10-48], rcx  # symbol_top
    db 0x89 db 0xe9  # mov ecx, ebp
# Symbols are never recycled. Store just the tag and the length in
# the fresh zeroed header. The name arena is smaller than 2^32 bytes.
    db 0xc6 db 0x40 db 0xff db 4  # mov byte [rax-1], SYMBOL
    db 0x89 db 0x28  # mov [rax],ebp
    db 0xc6 db 0x40 db 7 db 7  # UNBOUND in a fresh, zeroed cell
    db 0x89 db 2  # mov [rdx],eax (link was zero)
    db 0xf3 db 0xa4  # rep movsb
:Lfound
    pop rsi
    pop rbp
    ret

:escapes
    "ntr0" db 92 db 34
    db 10 db 9 db 13 db 0 db 92 db 34

# Keep the input limit check in short branch range of full.
# Return the input base in RDI and the number of bytes in RCX.
:read_path
    db 0x31 db 0xf6  # xor esi,esi (O_RDONLY)
    call open_path
    mov rsi, 0x2300000  # input
    push rsi
    mov rdx, 0x400001  # input capacity plus one overflow byte
    db 0x45 db 0x31 db 0xc0  # xor r8d,r8d (SYS_read)
    call transfer
# EOF sets CF. Filling even the extra byte clears it.
:Leof
    db 0x73 db 53  # rel8 jae full
    db 0x88 db 6  # mov [rsi],al (NUL at EOF)
    call close_fd
    pop rdi  # input
    db 0x89 db 0xf1  # mov ecx, esi
    db 0x29 db 0xf9  # sub ecx, edi
    ret

:Llist
    db 0xb1 db 41  # mov cl,41 (')')
# Consume the closing delimiter here: ')' for a nested list or NUL
# for the outer spine of read-all.
# A mismatched terminator reaches read_ready and is a syntax error.
:read_list
    push rcx
    db 0x6a db 1  # push NIL
    push rsp
    pop rdi
:Litem
    call skip
    db 0x3a db 0x44 db 0x24 db 8  # cmp al,[rsp+8]
    db 0x74 db 19  # rel8 je Ldone_list
    push rdi
    call read_ready
    pop rdi
    call reader_last
    db 0x89 db 0x07  # mov [rdi],eax (NIL slot has a zero upper half)
    db 0x8d db 0x78 db 0x0f  # lea edi,[rax+15]
    db 0xeb db 226  # rel8 jmp Litem
:Ldone_list
    pop rax
    pop rcx
    ret

:full
    call fatal
    "source or program too large" db 10 db 0

# During compilation use the static arena. Runtime read uses the active
# semispace directly and can never trigger a collection mid-datum.
:reader_last
    db 0x6a db 1  # push 1 (NIL)
    pop rdx
:reader_pair
    db 0x83 db 0xc3 db 0x18  # add ebx,24
    cmp rbx, [r10-40]  # arena_cap
    db 0x77 db 210  # rel8 ja full
    db 0x48 db 0xc7 db 0x43 db 0xe8 dd 0x202  # mov qword [rbx-24], PAIR
    mov [rbx-16], rax
    mov [rbx-8], rdx
    db 0x8d db 0x43 db 0xe9  # lea eax,[rbx-23]
    ret

# Read one datum at rsi. Iterate down list spines, recur on nesting.
:read_expr
    call skip
:read_ready
    cmp rsp, [r10-80]  # guard
    jb stack_error
    db 0x3c db 40  # cmp al, 40
    db 0x74 db 131  # rel8 je Llist
    db 0x84 db 0xc0  # test al,al
    db 0x74 db 76  # rel8 je syntax
    db 0x3c db 41  # cmp al, 41
    db 0x74 db 72  # rel8 je syntax
    db 0x3c db 34  # cmp al, 34
    db 0x74 db 22  # rel8 je Lstring
    db 0x3c db 39  # cmp al, 39
    db 0x75 db 121  # rel8 jne Latom
    call read_expr
    call reader_last
    db 0x92  # xchg eax,edx (last pair)
# Quote is the 51st builtin interned before any user names. Sum
# (32 + name length) rounded down to eight bytes for each of the
# preceding names. Their records occupy 0x6e0 bytes from 0x900000.
    mov rax, 0x9006e1  # tagged quote symbol
    db 0xeb db 174  # rel8 jmp reader_pair

:Lstring
    db 0x8d db 0x7b db 0x08  # lea edi,[rbx+8]
:Lchar
    cmp rdi, [r10-40]  # arena_cap
    db 0x73 db 128  # rel8 jae full
    db 0xac  # lodsb
    db 0x84 db 0xc0  # test al,al
    db 0x74 db 32  # rel8 je syntax
    db 0x3c db 34  # cmp al, 34
    db 0x74 db 105  # rel8 je Ldone_string
    db 0x3c db 92  # cmp al, 92
    db 0x75 db 60  # rel8 jne Lsave_char
# A trailing backslash reads NUL, which matches none of the escape keys.
    db 0xac  # lodsb
    db 0x3c db 120  # cmp al, 120
    db 0x74 db 40  # rel8 je Lescape
    push rdi
    lea rdi, escapes
    db 0x6a db 6  # push 6
    pop rcx
    db 0xf2 db 0xae  # repne scasb; values follow the six keys
    db 0x8a db 0x47 db 5  # mov al, [rdi+5]
    pop rdi
    db 0x74 db 36  # rel8 je Lsave_char
:syntax
    call fatal
    "invalid syntax" db 10 db 0

:Lescape
    call escape_digit
    db 0x6b db 0xd0 db 16  # imul edx,eax,16 (high nibble)
    call escape_digit
    db 0x09 db 0xd0  # or eax, edx
:Lsave_char
    db 0xaa  # stosb
    db 0xeb db 174  # rel8 jmp Lchar
:escape_digit
    db 0xac  # lodsb
    db 0x2c db 48  # sub al,48
    db 0x3c db 9  # cmp al,9
    db 0x76 db 10  # rel8 jbe digit_ok
# Both readers subtract ASCII zero before folding case. Modulo 256,
# only A..F and a..f then fall into the folded interval 49..54.
:hex_letter
    db 0x0c db 32  # or al,32
    db 0x2c db 49  # sub al,49
    db 0x3c db 5  # cmp al,5
    db 0x77 db 202  # rel8 ja syntax
    db 0x04 db 10  # add al,10
:digit_ok
    ret

:Latom
    db 0x8d db 0x7e db 0xff  # lea edi,[rsi-1]
# Space and lower bytes, semicolon and both parentheses end a token.
:Lscan
    db 0xac  # lodsb
    db 0x3c db 32  # cmp al,32
    db 0x76 db 37  # rel8 jbe atom_length
    db 0x3c db 59  # cmp al,59
    db 0x74 db 33  # rel8 je atom_length
    db 0x24 db 254  # and al,254
    db 0x3c db 40  # cmp al,40
    db 0x75 db 241  # rel8 jne Lscan
    db 0xeb db 25  # rel8 jmp atom_length
:Ldone_string
# skip clears EAX before the opening quote. All character reads
# replace only AL, and even a shifted hex nibble fits in that byte.
    db 0x88 db 0x27  # mov [rdi],ah (NUL)
    db 0x8d db 0x43 db 0x01  # lea eax,[rbx+1]
    db 0x8d db 0x4f db 0xf8  # lea ecx,[rdi-8]
    db 0x29 db 0xd9  # sub ecx, ebx
# The closing quote and the object header leave less than 2^24 bytes
# for the string in either the static arena or a semispace.
    db 0xc1 db 0xe1 db 8  # shl ecx,8
    db 0xb1 db 6  # mov cl, BYTES
    db 0x48 db 0x89 db 0x0b  # mov [rbx],rcx
    db 0x8d db 0x5f db 0x08  # lea ebx,[rdi+8]
    db 0x83 db 0xe3 db 0xf8  # and ebx, -8
    ret
:atom_length
    db 0xff db 0xce  # dec esi
    db 0x89 db 0xf1  # mov ecx, esi
    db 0x29 db 0xf9  # sub ecx, edi
    db 0x8a db 0x07  # mov al,[rdi] (Lscan keeps upper bits zero)
    db 0x3c db 110  # cmp al,'n'
    db 0x74 db 30  # rel8 je Lnil
    db 0x3c db 57  # cmp al,'9'
    db 0x77 db 75  # rel8 ja atom_name
    db 0x3c db 35  # cmp al,'#'
    db 0x75 db 38  # rel8 jne Lnumber
    db 0x83 db 0xf9 db 2  # cmp ecx, 2
    db 0x75 db 66  # rel8 jne atom_name
    db 0x80 db 0x7f db 1 db 102  # cmp byte [rdi+1],'f'
    db 0xb0 db 3  # mov al,FALSE
    db 0x74 db 8  # rel8 je Lreturn_bool
    db 0x80 db 0x7f db 1 db 116  # cmp byte [rdi+1],'t'
    db 0x75 db 52  # rel8 jne atom_name
    db 0xb0 db 5  # mov al,TRUE
:Lreturn_bool
    ret
:Lnil
    db 0x83 db 0xf9 db 3  # cmp ecx, 3
    db 0x75 db 44  # rel8 jne atom_name
    db 0x66 db 0x81 db 0x7f db 1 db 105 db 108  # cmp word [rdi+1], 'il'
    db 0x75 db 36  # rel8 jne atom_name
    db 0xb0 db 1  # mov al,NIL
    ret

:Lnumber
# read-s1: preserve digit-led tokens of at least 16 bytes as @symbols,
# matching the bootstrap compiler's u64 protection pass. Strings never
# enter this path. No collection runs mid-parse. Even the largest
# bytevector leaves space for its header and NUL in a 16 MiB arena,
# so the token plus one byte always fits in the inactive arena.
# Intern checks the smaller symbol arena before storing a new name.
    db 0x83 db 0xf9 db 0x10  # cmp ecx, 16
    db 0x72 db 33  # rel8 jb ordinary_number
    db 0x41 db 0x80 db 0x7a db 0xf8 db 59  # cmp byte [r10-8],read-s1
    db 0x75 db 26  # rel8 jne ordinary_number
    db 0x3c db 48  # cmp al,'0' (already <= '9')
    db 0x72 db 22  # rel8 jb ordinary_number
    push rcx
    db 0x89 db 0xfe  # mov esi,edi (rep movsb restores the scan cursor)
    mov rdi, [r10-64]  # spare
    push rdi
    db 0xb0 db 64  # mov al, '@'
    db 0xaa  # stosb
    db 0xf3 db 0xa4  # rep movsb
    pop rdi
    pop rcx
    db 0xff db 0xc1  # inc ecx
:atom_name
    jmp intern
:ordinary_number
# Walk the token with LODSB. ECX holds the end until the last digit
# or a decimal mismatch, which must intern the whole original name.
    db 0x89 db 0xf1  # mov ecx,esi
    db 0x89 db 0xfe  # mov esi,edi
    db 0x3c db 45  # cmp al,'-'
    db 0x75 db 6  # rel8 jne Lbase
    db 0xff db 0xc6  # inc esi
    db 0x39 db 0xce  # cmp esi,ecx
    db 0x74 db 78  # rel8 je number_name
:Lbase
    db 0x99  # cdq (EAX contains one ASCII byte)
# A token has a delimiter, so the second byte is readable even for '0'.
    db 0x0f db 0xb7 db 6  # movzx eax,word [rsi]
    db 0x80 db 0xcc db 32  # or ah,32 (fold X to x)
    db 0x66 db 0x3d db 48 db 120  # cmp ax,'0x'
    db 0x6a db 10  # push 10
    pop r9  # radix, preserving the prefix comparison
    db 0x75 db 10  # rel8 jne Lhex
    db 0x41 db 0xb1 db 16  # mov r9b,16
    db 0x83 db 0xc6 db 2  # add esi,2
    db 0x39 db 0xce  # cmp esi,ecx
    db 0x74 db 124  # rel8 je bad_list
:Lhex
    db 0x31 db 0xc0  # xor eax,eax
    db 0xac  # lodsb
    db 0x2c db 48  # sub al,48
    db 0x3c db 9  # cmp al,9
    db 0x76 db 11  # rel8 jbe Laccumulate
    db 0x41 db 0x80 db 0xf9 db 16  # cmp r9b,16
    db 0x75 db 36  # rel8 jne number_name
    call hex_letter
:Laccumulate
    imul rdx, r9
    db 0x70 db 103  # rel8 jo overflow
    add rdx, rax
    db 0x70 db 98  # rel8 jo overflow
    db 0x39 db 0xce  # cmp esi,ecx
    db 0x72 db 221  # rel8 jb Lhex
    db 0x48 db 0x92  # xchg rax,rdx (full-width accumulator)
    db 0x80 db 0x3f db 45  # cmp byte [rdi],'-'
    db 0x75 db 3  # rel8 jne Lfixnum
    neg rax
:Lfixnum
    add rax, rax
    db 0x70 db 79  # rel8 jo overflow
    ret

:number_name
    db 0x89 db 0xce  # mov esi,ecx
    db 0x29 db 0xf9  # sub ecx,edi
    db 0xeb db 153  # rel8 jmp atom_name

# Take one element from an argument or binding list. The pair test
# also rejects NIL, so a missing argument needs no separate check.
:take
    db 0x89 db 0xf0  # mov eax,esi (pairs fit, fixnums stay even)
    call kind
    db 0x75 db 58  # rel8 jne bad_list
    mov rax, [rsi+7]
    db 0x8b db 0x76 db 15  # mov esi,[rsi+15] (pair or NIL)
    db 0x83 db 0xfe db 1  # cmp esi, 1  # ZF set after the last element
    ret
:last
    call take
    db 0x75 db 40  # rel8 jne bad_list
    ret

# The adjusted count precedes the executable path and then the
# program arguments. Scan at full pointer width and copy like file input.
:do_argv
    call unsigned_size
    mov rdi, [r10-96]  # initial stack
    db 0x48 db 0x3b db 7  # cmp rax,[rdi] (argc)
    jae no_match
    db 0x48 db 0x8b db 0x7c db 0xc7 db 16  # mov rdi,[rdi+rax*8+16]
    db 0x6a db 255  # push -1
    pop rcx
:length_more
    db 0xff db 0xc1  # inc ecx
    db 0x80 db 0x3c db 0x0f db 0  # cmp byte [rdi+rcx],0
    db 0x75 db 248  # rel8 jne length_more
:read_copy
    jmp Lcopy_bytes

:bad_list
    jmp syntax

:overflow
    jmp arithmetic

:do_read
    call filename
    call read_path
# A direct read-s1 consumes the entire transient bytevector. Use the
# input scratch in place, keeping the usual reservation and root scan.
# Fall back to ordinary allocation when the file fills a semispace.
    db 0x41 db 0x80 db 0x3f db 59  # cmp byte [r15],read-s1
    db 0x75 db 225  # rel8 jne read_copy
    cmp rcx, [r10-16]
    db 0x73 db 219  # rel8 jae read_copy
:read_direct
    inc r15
    db 0x41 db 0xc6 db 0x42 db 0xf8 db 59  # mov byte [r10-8],read-s1
    db 0x83 db 0xef db 0x07  # sub edi, 7  # static base for parse_room; no header access
    mov [r13-8], rdi
    db 0xeb db 9  # rel8 jmp reserve_parse
# Borrow the heap cursor until the complete datum has been built.
# Reserve a conservative two pairs per input byte (quote expansion)
# plus the outer list cell. Collect only if that budget does not fit.
:do_all
:do_parse
    mov [r10-8], rax  # 59 preserves wide words
    call top_byte_length
:reserve_parse
# No source can exceed 16 MiB. Even the full reservation fits in EDX.
    db 0x6b db 0xd1 db 48  # imul edx,ecx,48
    db 0x49 db 0x8d db 0x54 db 0x14 db 24  # lea rdx,[r12+rdx+24]
    cmp rdx, [r10-40]
    db 0x76 db 5  # rel8 jbe parse_room
    call collect
:parse_room
    mov rsi, [r13-8]
    db 0x83 db 0xc6 db 0x07  # add esi, 7
# skip consumes the trailing NUL. For read, it stops short of this
# address on either a second token or an embedded NUL.
    db 0x8d db 0x6c db 0x0e db 1  # lea ebp,[rsi+rcx+1]
    mov rbx, r12
    db 0x41 db 0x80 db 0x7a db 0xf8 db 40  # cmp byte [r10-8],read
    db 0x74 db 9  # rel8 je parse_one
    db 0x31 db 0xc9  # xor ecx,ecx
    call read_list
    db 0xeb db 12  # rel8 jmp parse_done
:parse_one
    call read_expr
    push rax
    call skip
    pop rax
:parse_done
    db 0x39 db 0xee  # cmp esi,ebp
    db 0x75 db 133  # rel8 jne bad_list
    mov r12, rbx
    jmp replace

# Linux x86-64 only. Paths supplied by Lisp are bytevectors with a
# guaranteed trailing NUL. Reject empty paths and embedded terminators.
:filename
    call top_byte_length
    db 0x89 db 0xf7  # mov edi,esi
    push rdi
# For an empty path SCASB makes no comparisons and leaves ZF set.
    db 0x31 db 0xc0  # xor eax, eax
    db 0xf2 db 0xae  # repne scasb
    pop rdi
    db 0x74 db 1  # rel8 je io_error
    ret

:io_error
    call fatal
    "file error" db 10 db 0

# Return the matching slot in ECX with CF clear, or CF set for NIL.
# The input is a proper list. Every pair pointer is greater than NIL.
:find_formal
    db 0x31 db 0xc9  # xor ecx,ecx
:Lslot
    cmp r9, 2
    db 0x72 db 14  # rel8 jb slot_done
    cmp rax, [r9+7]
    db 0x74 db 8  # rel8 je slot_done
    mov r9, [r9+15]
    db 0xff db 0xc1  # inc ecx
    db 0xeb db 236  # rel8 jmp Lslot
:slot_done
    ret

# r11 = object kind or the immediate tag bit (0 or 1). Only inspect
# a header after ruling out every non-pointer representation.
# Return ZF set for pairs, including when called through top_kind.
:top_kind
    mov rax, [r13-8]
:kind
    db 0x41 db 0x89 db 0xc3  # mov r11d,eax
    db 0x41 db 0x83 db 0xe3 db 1  # and r11d,1
    db 0x74 db 10  # rel8 je kind_done
    cmp rax, r10
    db 0x72 db 5  # rel8 jb kind_done
    db 0x44 db 0x0f db 0xb6 db 0x58 db 0xff  # movzx r11d,byte [rax-1]
:kind_done
    cmp r11, 2  # PAIR
    ret

# Test symbol arguments and formal names without changing the value.
:top_symbol
    mov rax, [r13-8]
:is_symbol
    call kind
    cmp r11, 4
    ret

:close_fd
    db 0x6a db 3  # push SYS_close
    db 0xeb db 2  # rel8 jmp fd_syscall
:open_path
    db 0x6a db 2  # push SYS_open (path RDI, flags RSI, mode RDX)
:fd_syscall
    pop rax
    syscall
:check_fd
# File descriptors are ints. Reads and writes are arena-bounded, so
# their byte counts and negative syscall errors also fit signed EAX.
    db 0x85 db 0xc0  # test eax,eax
    db 0x7c db 161  # rel8 jl io_error
    db 0x97  # xchg eax,edi (file descriptor or zero after close)
    ret

:no_room
    jmp full

# Compiler: rax datum, rsi arguments, rdx tail flag, rbp lexical scopes.
# R12 is free until Lrun. Its low byte selects the local load within a
# lambda, switching to the possibly boxed form after a nested lambda.
# Keep the bytecode cursor in rdi for both byte and word stores.
# Branch targets, constants and symbol-cell addresses are inline u64s.
# Branch targets fit in 32 bits. Their reserved words start out zero.
:emit_pop
    db 0xb0 db 7  # emit pop
:emit
    db 0x81 db 0xff dd 0x20ffff0  # cmp edi,0x20ffff0
    db 0x77 db 241  # rel8 ja no_room
    db 0xaa  # stosb
    ret

# Resolve lexical references now, not on every execution. CF=1 on hit,
# rcx = slot, rdx = number of links from the current frame.
:lookup
    mov r8, rbp
    db 0x31 db 0xd2  # xor edx, edx
:Lscope
    test r8, r8
    db 0x74 db 23  # rel8 je lookup_done
    db 0x4d db 0x8b db 0x08  # mov r9,[r8] (formals)
    call find_formal
    db 0x73 db 8  # rel8 jae Lhit
    mov r8, [r8+8]  # enclosing scope
    db 0xff db 0xc2  # inc edx
    db 0xeb db 233  # rel8 jmp Lscope
:Lhit
# Both outer reads and assignments encode the link count in a byte.
# Each enclosing lambda keeps at least 32 bytes on the guarded stack:
# skip address, parent, formals and the return address of call Lbegin.
# The 2 MiB guard at expr therefore bounds a hit to fewer than 65536
# links. Checking DH rejects every depth above 255.
    db 0x80 db 0xfe db 1  # cmp dh,1 (CF set for a valid depth)
    db 0x73 db 206  # rel8 jae no_room
:lookup_done
    ret  # CF clear on a miss, set on a valid hit

# compile and operand restore the argument cursor and the caller's tail flag.
# take_operand and last_operand advance the cursor before saving it.
# Operands never inherit tail position. Every recursive path checks the
# stack at expr, including jumps from special forms.
:compile
    push rsi
    push rdx
    db 0xeb db 16  # rel8 jmp compile_expr
:take_operand
    call take
    db 0xeb db 5  # rel8 jmp operand
:last_operand
    call last
:operand
    push rsi
    push rdx
    db 0x31 db 0xd2  # xor edx, edx
:compile_expr
    call expr
    pop rdx
    pop rsi
    ret
:expr
    cmp rsp, [r10-80]  # guard
    jb stack_error
    call kind
    db 0x74 db 104  # rel8 je application
    cmp r11, 4  # SYMBOL
    db 0x75 db 85  # rel8 jne literal
    call lookup
    db 0x73 db 15  # rel8 jae Lglobal
    db 0x85 db 0xd2  # test edx, edx
    db 0x75 db 53  # rel8 jne Lfree
    db 0x44 db 0x88 db 0xe0  # mov al,r12b (local or captured)
:emit_index
    call emit
:emit_slot_index
    db 0x91  # xchg eax,ecx (slot or arity)
    db 0xaa  # stosb
    ret
:Lglobal
# Only builtin tags and UNBOUND can occur here. All fit in one byte.
    db 0x83 db 0xc0 db 0x07  # add eax, 7  # PAY
    db 0x80 db 0x38 db 121  # cmp byte [rax], FORM_MIN
    db 0x73 db 45  # rel8 jae bad_definition
    db 0xb1 db 2  # mov cl, OP_get
    db 0xeb db 53  # rel8 jmp emit_word

:Lbegin
    call take
    db 0x74 db 192  # rel8 je expr
    call operand
    call emit_pop
    db 0xeb db 237  # rel8 jmp Lbegin

:bind_slot
    push rcx
    call last_operand
    pop rcx
    db 0xb0 db 62  # emit assign
    db 0xeb db 2  # rel8 jmp emit_slot
:Lfree
    db 0xb0 db 5  # emit outer
:emit_slot
    call emit
    db 0x92  # xchg eax,edx (link count)
    db 0xaa  # stosb
    db 0xeb db 200  # rel8 jmp emit_slot_index
:bad_definition
    jmp syntax

# Keep the saved-word emitter in range of both global reads and writes.
:Lquote
    call last
:literal
    db 0xb1 db 1  # mov cl, OP_const
:emit_word
    push rax
    db 0x91  # xchg eax,ecx (opcode)
:emit_saved
    call emit
    pop rax
    db 0x48 db 0xab  # stosq
    ret

:application
    db 0x8b db 0x70 db 15  # mov esi,[rax+15] (pair or NIL)
    mov rax, [rax+7]
    call is_symbol
    db 0x75 db 97  # rel8 jne Ldynamic
    push rdx
    call lookup
    pop rdx
    db 0x72 db 88  # rel8 jb Ldynamic
# At compile time every global cell is an immediate builtin tag or UNBOUND.
    db 0x8b db 0x48 db 7  # mov ecx,[rax+7]
    db 0x80 db 0xf9 db 7  # cmp cl, UNBOUND
    db 0x74 db 80  # rel8 je Ldynamic
    db 0x89 db 0xc8  # mov eax,ecx
    db 0x3c db 121  # cmp al, F_quote
    db 0x72 db 81  # rel8 jb primitive
    db 0x74 db 199  # rel8 je Lquote
    db 0x3c db 125  # cmp al, F_if
    db 0x74 db 102  # rel8 je Lif
    db 0x3c db 127  # cmp al, F_begin
    db 0x74 db 145  # rel8 je Lbegin
# Only define is still below begin. Lambda and let share the long branch.
    db 0x72 db 8  # rel8 jb Ldefine
    db 0x3c db 133  # cmp al, F_set
    jb lambda_or_let
# Define and set! share binding validation.
:Ldefine
# Definitions always bind global cells; formal parameters are local.
    call take
    call is_symbol
    db 0x75 db 164  # rel8 jne bad_definition
    db 0x80 db 0xf9 db 133  # cmp cl, F_set (search lexical scopes first)
    db 0x75 db 19  # rel8 jne bind_global
    call lookup
    db 0x72 db 130  # rel8 jb bind_slot
    push rax
    call Lglobal  # verify the old binding exists
    call emit_pop
    pop rax
:bind_global
    db 0x83 db 0xc0 db 0x07  # add eax, 7  # PAY
    db 0x80 db 0x38 db 7  # cmp byte [rax], UNBOUND
    db 0x75 db 132  # rel8 jne bad_definition
    push rax
    call last_operand
    db 0xb0 db 3  # mov al, OP_put
    db 0xeb db 136  # rel8 jmp emit_saved
:Ldynamic
    call operand
:dynamic_args
    db 0x31 db 0xc9  # xor ecx,ecx
:primitive
    db 0xd1 db 0xe9  # shr ecx,1 (direct opcode or zero for dynamic)
:Largs
    push rdi  # first argument bytecode address
    push rcx
    db 0x6a db 0  # push argument count
:Larg
    db 0x83 db 0xfe db 1  # cmp esi,NIL
    db 0x74 db 107  # rel8 je Lapply
    call take_operand
    pop rax
    db 0x04 db 1  # add al,1 (reject the 256th argument)
    push rax
    db 0x75 db 240  # rel8 jne Larg
:bad_arity
    jmp arity_error

# Keep both the IF dispatch and the branch from Larg to Lapply short.
:Lif
    push rdi  # start of condition
    call take_operand
    db 0xb0 db 9  # emit jf
    call emit
    push rdi
    db 0x83 db 0xc7 db 8  # add edi, 8
    call take
    call compile
    db 0x6b db 0xc2 db 4  # imul eax,edx,4
    db 0x04 db 8  # add al,8 (jmp for a value, ret in tail position)
    call emit
    pop rax
    pop rcx
    db 0x85 db 0xd2  # test edx,edx
    db 0x75 db 15  # rel8 jne then_return
    push rdi
    db 0x83 db 0xc7 db 8  # add edi, 8
    db 0x89 db 0x38  # mov [rax], edi
    call last_operand  # non-tail else branch
    pop rax
    db 0x89 db 0x38  # mov [rax], edi
    ret
:then_return
    db 0x89 db 0x38  # mov [rax], edi
# A leading LT_LOCAL consumes 11 bytes. JF and RET take another 10,
# leaving two bytes for the rest of the condition and the then arm.
# If the condition extends past LT_LOCAL, byte 20 is in the zero high
# half of the JF target, not LOCAL. Only unary self calls inline this
# pattern, so both locals then have slot zero. For all other calls
# LT_GUARD executes as LT_LOCAL without skipping the then arm.
    db 0x8d db 0x41 db 23  # lea eax,[rcx+23] (LT_LOCAL, JF, LOCAL, RET)
    db 0x39 db 0xf8  # cmp eax,edi
    db 0x75 db 14  # rel8 jne plain_else
    db 0x80 db 0x39 db 65  # cmp byte [rcx],LT_LOCAL
    db 0x75 db 9  # rel8 jne plain_else
    db 0x80 db 0x79 db 20 db 4  # cmp byte [rcx+20],LOCAL
    db 0x75 db 3  # rel8 jne plain_else
    db 0xc6 db 1 db 67  # mov byte [rcx], LT_GUARD
:plain_else
    call last
    jmp expr

:Lapply
    pop rcx  # arity
    pop rax  # opcode
    pop rsi
    db 0x85 db 0xc0  # test eax,eax
    db 0x74 db 65  # rel8 je Lindirect
    db 0x3a db 0x88 dd 0x800300  # cmp cl,[arities+rax]
    db 0x75 db 145  # rel8 jne bad_arity
# Fuse exact shapes only. A local is two bytes; an immediate is nine.
# Never reorder effects or fuse shadowed primitives (Ldynamic).
    db 0x89 db 0xf9  # mov ecx, edi
    db 0x29 db 0xf1  # sub ecx, esi
    db 0x83 db 0xf9 db 2  # cmp ecx, 2
    db 0x74 db 34  # rel8 je unary_local
    db 0x83 db 0xf9 db 11  # cmp ecx, 11
    db 0x75 db 24  # rel8 jne ordinary
    db 0x80 db 0x7e db 2 db 1  # cmp byte [rsi+2],const
    db 0x75 db 18  # rel8 jne ordinary
    db 0x3c db 0x13  # cmp al, 19
    db 0x74 db 23  # rel8 je fuse_local
    db 0xf6 db 0x46 db 3 db 1  # test byte [rsi+3],1 (fixnum)
    db 0x75 db 8  # rel8 jne ordinary
# Direct primitive opcodes start at 13. Only 13 and 14 take this edge.
    db 0x3c db 0x0e  # cmp al, 14
    db 0x76 db 13  # rel8 jbe fuse_local
    db 0x3c db 0x12  # cmp al, 18
    db 0x74 db 9  # rel8 je fuse_local
:ordinary
    jmp emit
:unary_local
# A two-byte sequence starting with LOCAL encodes one argument.
# Opcodes 13..20 are binary, so the arity check rules them out.
    db 0x3c db 0x19  # cmp al, 25
    db 0x77 db 247  # rel8 ja ordinary
:fuse_local
    db 0x80 db 0x3e db 4  # cmp byte [rsi],local
    db 0x75 db 242  # rel8 jne ordinary
    db 0x04 db 47  # add al, 47
    db 0x88 db 0x06  # mov byte [rsi],al
    ret
:Lindirect
    db 0x8d db 0x42 db 10  # lea eax,[rdx+10] (call or tail)
    jmp emit_index

:lambda_or_let
    db 0x3c db 129  # cmp al, F_lambda
    db 0x74 db 70  # rel8 je Llambda
# Lower (let ((x a) (y b)) body ...) to an immediate lambda call.
# Split the private binding list in place, retaining source order.
# Its cars become the formals. Link the single-element initializer
# tails into the argument list, checking each binding with last.
:Llet
    push rdx
    call take
    push rsi  # body
    db 0x96  # xchg eax,esi (list pointers fit and fixnums stay even)
    push rsi  # formals
    db 0x6a db 1  # push NIL (argument list)
    push rsp
    pop rdx  # next initializer link
:let_more
    db 0x83 db 0xfe db 1  # cmp esi, 1
    db 0x74 db 31  # rel8 je let_done
    db 0x89 db 0xf1  # mov ecx,esi (binding)
    call take
    push rsi
    db 0x96  # xchg eax,esi (list cursor)
    call take
    mov [rcx+7], rax  # name
# Replace either the pushed NIL or a tail verified NIL by last.
# The upper half is already zero, and every list address fits in ESI.
    db 0x89 db 0x32  # mov [rdx],esi (initializer list)
    db 0x8d db 0x56 db 15  # lea edx,[rsi+15]
    call last
    pop rsi
    db 0xeb db 220  # rel8 jmp let_more
:let_done
    pop rcx  # arguments
    pop rax  # formals
    pop rsi  # body
    push rcx
    call lambda_body
    pop rsi
    pop rdx
    jmp dynamic_args

:bad_formals
    jmp syntax

# R15 holds the enclosing arity while compiling. Save it alongside the
# skip address for the VM, and restore it from there after the body.
:Llambda
    call take
:lambda_body
    push rax
    db 0xb0 db 6  # emit lambda
    call emit
    pop rax
    push rdi
    db 0x44 db 0x88 db 0x7f db 8  # mov [rdi+8],r15b (captured frame width)
    db 0x83 db 0xc7 db 9  # add edi, 9
# Scopes exist only during compilation. Link the formals and parent
# directly on the stack instead of allocating a permanent AST pair.
    push rbp
    push rax
    push rsp
    pop rbp
# Walk the formal list with the same checked pair extraction as let.
:count_params
    push rsi
    db 0x96  # xchg eax,esi (list cursor)
    db 0x31 db 0xd2  # xor edx,edx (arity)
:Lparam
    db 0x83 db 0xfe db 1  # cmp esi,NIL
    db 0x74 db 32  # rel8 je Lcounted
    call take
    call is_symbol
    db 0x75 db 204  # rel8 jne bad_formals
    mov r9, rsi
    call find_formal
    db 0x73 db 194  # rel8 jae bad_formals
    db 0x80 db 0xc2 db 1  # add dl,1 (reject the 256th parameter)
    db 0x75 db 224  # rel8 jne Lparam
    jmp arity_error
:Lcounted
    db 0x41 db 0x89 db 0xd7  # mov r15d,edx
    db 0x92  # xchg eax,edx (arity prefixes body)
    db 0xaa  # stosb
# All bytecode branches within a function go forward. Before the first
# nested lambda the current frame cannot have been captured, so emit
# direct slot reads. Once we return to the parent it may need unboxing.
    db 0x41 db 0xb4 db 4  # mov r12b,OP_local
    db 0x89 db 0xf2  # mov edx,esi (NIL is 1, the tail flag)
    pop rsi  # body
    call Lbegin
    db 0x41 db 0xb4 db 63  # mov r12b,OP_captured_local
    db 0xb0 db 12  # emit ret
    call emit
    pop rcx  # discard formals
    pop rbp
    pop rax
    db 0x44 db 0x8a db 0x78 db 8  # mov r15b,[rax+8] (restore width)
    db 0x89 db 0x38  # mov [rax], edi (skip embedded body)
    ret

:do_beq
    sub r13, 8
    mov rax, [r13]
    call byte_args
    db 0x39 db 0xca  # cmp edx,ecx
    db 0x75 db 16  # rel8 jne bytes_result
# For fewer than eight bytes SHR sets ZF and CMPSQ does not change it.
    shr rcx, 3
    db 0xf3 db 0x48 db 0xa7  # repe cmpsq
    db 0x75 db 7  # rel8 jne bytes_result
# Matched words leave RCX zero. Compare only the remaining bytes, not
# uninitialized padding after the NUL. For an empty tail AND sets ZF.
    db 0x88 db 0xd1  # mov cl,dl
    db 0x80 db 0xe1 db 7  # and cl,7
    db 0xf3 db 0xa6  # repe cmpsb
:bytes_result
    jmp eq_result

# Runtime objects: header followed by count Lisp values, or count bytes
# plus a NUL for syscall paths. count is bounded by HEAP before tagging.
:words
    mov rcx, rax
    shr rcx, 8
    db 0x3c db 6  # cmp al, BYTES
    db 0x75 db 5  # rel8 jne Lword_count
    db 0xc1 db 0xe9 db 0x03  # shr ecx,3
    db 0xff db 0xc1  # inc ecx
:Lword_count
    db 0xff db 0xc1  # inc ecx
    ret

:oom
    call fatal
    "heap exhausted" db 10 db 0

:do_emit
    mov rax, [r13-8]
    call checked_byte
    db 0x92  # xchg eax,edx (byte)
    call char
    db 0x31 db 0xc0  # xor eax,eax (return true through the equality handler)
    db 0xeb db 192  # rel8 jmp bytes_result

# Allocate a header in rax and reserve its payload. Allocation safepoints
# have no live mobile pointers in registers: operands remain on the VM
# value stack until allocation completes. Preserve rbx and rbp. Return
# the tagged pointer in rax, the payload address in rdi and the number
# of payload words in rcx. Bytevectors include space for the final NUL.
:alloc
    call words
    db 0x49 db 0x8d db 0x14 db 0xcc  # lea rdx, [r12+rcx*8]
    cmp rdx, [r10-40]  # limit
    db 0x76 db 17  # rel8 jbe Lfits
    push rax
    call collect
    pop rax
    db 0x49 db 0x8d db 0x14 db 0xcc  # lea rdx, [r12+rcx*8]
    cmp rdx, [r10-40]  # limit
    db 0x77 db 184  # rel8 ja oom
:Lfits
    db 0x49 db 0x94  # xchg rax,r12
    db 0x4c db 0x89 db 0x20  # mov [rax],r12
    db 0xff db 0xc0  # inc eax
    db 0x8d db 0x78 db 0x07  # lea edi,[rax+7]
    mov r12, rdx
    db 0xff db 0xc9  # dec ecx (payload words)
    ret

# Cheney collection. A low bit in an old header marks a forwarding
# pointer. Quoted pairs can be mutated, so scan the static arena too.
:collect
    push rcx  # preserve the parse length or allocation word count
    push rbx
    push rbp
    mov r12, [r10-64]  # spare
    mov rbx, 0x2100000  # values
# Both scans are nonempty: the value stack starts with a NIL slot
# and the symbol table already contains the builtin names.
:Lroots
    call forward
    cmp rbx, r13
    db 0x72 db 246  # rel8 jb Lroots
:Lglobals
# Walk densely packed symbols rather than all 16384 hash buckets.
# Each record occupies align8(24 + name length + 1) bytes.
    mov rbp, 0x900000
:Lsymbol
    db 0x8d db 0x5d db 0x08  # lea ebx,[rbp+8] (global cell)
    call forward
    db 0x8b db 0x45 db 1  # mov eax,[rbp+1] (length above the symbol tag)
    db 0x8d db 0x6c db 0x05 db 32  # lea ebp,[rbp+rax+32]
    db 0x83 db 0xe5 db 0xf8  # and ebp,-8
    cmp rbp, [r10-48]  # symbol_top
    db 0x72 db 232  # rel8 jb Lsymbol
:static_roots
# The fixed arena ends below either semispace. When we reach its exact
# end, continue at the start of to-space. Follow the moving frontier in
# r12 so newly forwarded objects are included in the same scan.
    mov rbp, 0xd00000  # start static scan at the first object
:skip_payload
    db 0x89 db 0xeb  # mov ebx,ebp
:scan_objects
    cmp rbx, [r10-24]  # static limit
    db 0x75 db 4  # rel8 jne scan_next
    mov rbx, [r10-64]  # spare
# Only stored headers are narrow. Even a bytevector must leave room
# for its header and NUL in at most 16 MiB, so its count fits in 24
# bits. Keep the full header in alloc until the request has passed.
:scan_next
    cmp rbx, r12
    db 0x73 db 28  # rel8 jae Lflip
    db 0x8b db 3  # mov eax,[rbx]
    call words
    db 0x8d db 0x2c db 0xcb  # lea ebp,[rbx+rcx*8]
    db 0x3c db 6  # cmp al, BYTES
    db 0x74 db 225  # rel8 je skip_payload
    db 0x83 db 0xc3 db 0x08  # add ebx, 8
:fields
    db 0x39 db 0xeb  # cmp ebx,ebp
    db 0x73 db 220  # rel8 jae scan_objects
    call forward
    db 0xeb db 245  # rel8 jmp fields
:Lflip
    pop rbp
    pop rbx
    pop rcx
:flip_spaces
# The two 32 MiB arenas have fixed bases that differ in bits 25 and 26.
# A smaller test heap changes the allocation limit, not the bases.
    mov rax, [r10-64]  # spare
    db 0x41 db 0x80 db 0x72 db 0xc3 db 6  # xor byte [r10-61],6 (spare)
    add rax, [r10-16]  # semispace size
    mov [r10-40], rax  # limit
    ret

:forward
# Before collection only the active semispace contains live objects.
# All nonmoving addresses (including closure IPs and the input scratch)
# are below both semispaces. Each root or copied field is visited once,
# before it can contain a to-space address. Repeated references still
# point at the old header, which may now hold a forwarding pointer.
# Stored headers and pointers have a zero high half. Update only
# their low halves; the payload itself is copied in full words.
    db 0x8b db 3  # mov eax,[rbx] (odd values fit in 32 bits)
    db 0xa8 db 1  # test al,1
    db 0x74 db 39  # rel8 je Lstatic
    db 0x3d dd 0x2800000  # cmp eax,0x2800000 (first semispace)
    db 0x72 db 32  # rel8 jb Lstatic
    db 0x96  # xchg eax,esi (object)
    db 0xff db 0xce  # dec esi
    db 0x8b db 6  # mov eax,[rsi]
    db 0xa8 db 1  # test al, 1
    db 0x75 db 21  # rel8 jne Lforwarded
    call words
    mov rdi, r12
    db 0x89 db 0xf2  # mov edx, esi
    db 0x8d db 0x47 db 1  # lea eax,[rdi+1] (new tagged pointer)
    db 0xf3 db 0x48 db 0xa5  # rep movsq
    db 0x89 db 2  # mov [rdx],eax
    mov r12, rdi
:Lforwarded
    db 0x89 db 3  # mov [rbx],eax
:Lstatic
    db 0x83 db 0xc3 db 0x08  # add ebx, 8 (advance to the next slot)
    ret

# VM: r15 IP, r14 frame, r13 next value slot, r12 allocation frontier.
# Frames contain callee, arguments and temporaries. The native stack
# holds return IPs and nonmoving frame bases, never unrooted heap values.
:do_outer
    call captured
    mov rax, [rax+7]
    db 0xeb db 57  # rel8 jmp push_result
# Keep common bytecode transitions on direct branches. A discarded
# expression often precedes a global lookup. A conditional used as
# a test can jump straight to another conditional.
:do_jmp
    db 0x45 db 0x8b db 0x3f  # mov r15d,[r15] (targets lie in the code arena)
    db 0x41 db 0x80 db 0x3f db 9  # cmp byte [r15],OP_jf
    db 0x75 db 69  # rel8 jne next
    inc r15
:do_jf
    sub r13, 8
    db 0x49 db 0x83 db 0x7d db 0 db 3  # cmp qword [r13],FALSE
    db 0x74 db 233  # rel8 je do_jmp
    db 0x41 db 0x83 db 0xc7 db 8  # add r15d,8 (skip low arena target)
    db 0xeb db 49  # rel8 jmp next
:do_pop
    sub r13, 8
    db 0x41 db 0x80 db 0x3f db 2  # cmp byte [r15],OP_get
    db 0x75 db 39  # rel8 jne next
    inc r15
# Read cells and inline operands with mod=00. The RAX and R15 bases
# need no displacement byte. Slot and arity bytes are unsigned.
:do_get
    db 0x49 db 0x8b db 7  # mov rax, [r15]
    db 0x48 db 0x8b db 0  # mov rax, [rax]
    add r15, 8
    db 0x83 db 0xf8 db 7  # cmp eax,UNBOUND (fixnums are even)
    db 0x74 db 65  # rel8 je unbound
:push_result
    cmp r13, 0x2300000
    jae value_limit
    add r13, 8
:replace
    mov [r13-8], rax
:next
    db 0x41 db 0x0f db 0xb6 db 7  # movzx eax,byte [r15]
    add r15, 1
# Dispatch frequent loads, branches and local pair accesses directly.
# Initial entry and returns still go through resume_dispatch (see below).
:common
    db 0x3c db 4  # cmp al,OP_local
    db 0x74 db 64  # rel8 je do_local
    db 0x3c db 2  # cmp al,OP_get
    db 0x74 db 204  # rel8 je do_get
    db 0x3c db 1  # cmp al,OP_const
    db 0x74 db 47  # rel8 je do_const
    db 0x3c db 69  # cmp al,local_cdr
    db 0x74 db 81  # rel8 je local_cdr
    db 0x3c db 68  # cmp al,local_car
    db 0x74 db 77  # rel8 je local_car
    db 0x3c db 7  # cmp al,OP_pop
    db 0x74 db 175  # rel8 je do_pop
    db 0x3c db 9  # cmp al,OP_jf
    db 0x74 db 154  # rel8 je do_jf
    db 0x3c db 8  # cmp al,OP_jmp
    db 0x74 db 138  # rel8 je do_jmp
    db 0x41 db 0xff db 0x24 db 0xc2  # jmp [r10+rax*8]
:unbound
    call fatal
    "undefined symbol" db 10 db 0

# Push constants directly. RET normally pops the result, and the
# value_limit path handles the case where even that slot is taken.
:do_const
    db 0x49 db 0x8b db 7  # mov rax, [r15]
    add r15, 8
    db 0xeb db 159  # rel8 jmp push_result
:do_local
    db 0x49 db 0x0f db 0xb6 db 0x3f  # movzx rdi,byte [r15]
    inc r15
    db 0x49 db 0x8b db 0x44 db 0xfe db 8  # mov rax,[r14+rdi*8+8]
:push_or_return
    db 0x41 db 0x80 db 0x3f db 12  # cmp byte [r15],RET
    je return_value
    db 0xeb db 135  # rel8 jmp push_result
:bad_pair
    jmp type_error
:local_car
:local_cdr
    db 0x89 db 0xc2  # mov edx, eax  # adjacent opcodes 68 and 69
    db 0x49 db 0x0f db 0xb6 db 0x3f  # movzx rdi,byte [r15]
    inc r15
    db 0x49 db 0x8b db 0x44 db 0xfe db 8  # mov rax,[r14+rdi*8+8]
    db 0x83 db 0xe2 db 0x01  # and edx, 1
# Keep chained car/cdr results in RAX. Fetch the next opcode while
# checking the current value, before dereferencing its payload.
:pair_chain
    db 0x49 db 0x0f db 0xb6 db 0x3f  # movzx rdi,byte [r15]
    db 0xa8 db 1  # test al,1
    db 0x74 db 226  # rel8 je bad_pair
    cmp rax, r10
    db 0x72 db 221  # rel8 jb bad_pair
    db 0x80 db 0x78 db 0xff db 2  # cmp byte [rax-1],PAIR
    db 0x75 db 215  # rel8 jne bad_pair
    db 0x48 db 0x8b db 0x44 db 0xd0 db 7  # mov rax,[rax+rdx*8+7]
    db 0x8d db 0x57 db 0xeb  # lea edx,[rdi-21] (car or cdr)
    db 0x83 db 0xfa db 1  # cmp edx, 1
    db 0x77 db 190  # rel8 ja push_or_return
    inc r15
    db 0xeb db 219  # rel8 jmp pair_chain
# A previous lambda might have captured the frame. Its branch might
# also have been skipped, leaving the slot unboxed.
:captured_local
    call local_slot
    db 0x48 db 0x8b db 7  # mov rax, [rdi]
    db 0xeb db 175  # rel8 jmp push_or_return
:local_equal
:local_predicate
    db 0x92  # xchg eax,edx (opcode)
    db 0x49 db 0x0f db 0xb6 db 0x3f  # movzx rdi,byte [r15]
    inc r15
    db 0x49 db 0x8b db 0x44 db 0xfe db 8  # mov rax,[r14+rdi*8+8]
    db 0x80 db 0xfa db 0x42  # cmp dl, 66 (EQ_LOCAL)
    db 0x75 db 10  # rel8 jne classify
    cmp rax, [r15+1]
    db 0x4d db 0x8d db 0x7f db 9  # lea r15,[r15+9] (preserve ZF)
    db 0xeb db 29  # rel8 jmp predicate
:classify
    db 0x80 db 0xfa db 0x47  # cmp dl, 71
    db 0x74 db 11  # rel8 je test_pair
    db 0x72 db 4  # rel8 jb test_nil
    db 0xa8 db 1  # test al,1
    db 0xeb db 18  # rel8 jmp predicate
:test_nil
    db 0x83 db 0xf8 db 1  # cmp eax,1 (fixnums are even, pointers fit in EAX)
    db 0xeb db 13  # rel8 jmp predicate
# Local pair tests need only ZF. Reject fixnums and immediate tags
# before inspecting the header, just as in pair_chain.
:test_pair
    db 0xa8 db 1  # test al,1
    db 0x74 db 26  # rel8 je predicate_false
    cmp rax, r10
    db 0x72 db 21  # rel8 jb predicate_false
    db 0x80 db 0x78 db 0xff db 2  # cmp byte [rax-1],PAIR
:predicate
    db 0x75 db 15  # rel8 jne predicate_false
# Both local comparisons and type tests consume a following JF without
# pushing a boolean. Resume at the chosen IP even for another predicate.
:predicate_true
    db 0x41 db 0x80 db 0x3f db 9  # cmp byte [r15],JF
    db 0x75 db 72  # rel8 jne local_yes
    add r15, 9  # skip JF and target
    jmp next
:predicate_false
    db 0x41 db 0x80 db 0x3f db 9  # cmp byte [r15],JF
    db 0x75 db 61  # rel8 jne local_no
    db 0x45 db 0x8b db 0x7f db 1  # mov r15d,[r15+1]
    jmp next

# Both predicate outcomes either resume at next or branch over these
# handlers to produce a boolean.
:do_error
    call top_byte_length
# Every bytevector owns a trailing NUL. On this terminal path replace
# it by a newline and write both with the normal short-write loop.
    db 0xc6 db 4 db 0x0e db 10  # mov byte [rsi+rcx],10
    db 0x8d db 0x51 db 1  # lea edx,[rcx+1]
    db 0x6a db 2  # push 2
    pop rdi
    call write_all
    jmp exit_error

# Printing, assignment and guarded calls share a single result path.
:do_print
    mov rax, [r13-8]
    call display
    db 0xb0 db 10  # mov al, character
    call char  # one byte written, so RAX already holds NIL
    db 0xeb db 84  # rel8 jmp replace_local

:do_gc
    call collect
:local_yes
    db 0x6a db 5  # push TRUE
    db 0xeb db 2  # rel8 jmp local_result_done
:local_no
    db 0x6a db 3  # push FALSE
:local_result_done
    pop rax
:push_local
    jmp push_result
:lt_ready
    cmp rax, rcx
    db 0x7c db 161  # rel8 jl predicate_true
    db 0xeb db 174  # rel8 jmp predicate_false
:bad_local
    jmp type_error

# All three local arithmetic operations take the same slot and fixnum
# immediate. Odd values are never fixnums.
:local_math
:local_lt
    db 0x92  # xchg eax,edx (opcode)
    db 0x49 db 0x0f db 0xb6 db 0x3f  # movzx rdi,byte [r15]
    db 0x49 db 0x8b db 0x44 db 0xfe db 8  # mov rax,[r14+rdi*8+8]
    db 0xa8 db 1  # test al, 1
    db 0x75 db 237  # rel8 jne bad_local
    mov rcx, [r15+2]
    add r15, 10
    db 0x80 db 0xfa db 61  # cmp dl,SUB_LOCAL (above: LT_LOCAL or LT_GUARD)
    db 0x77 db 217  # rel8 ja lt_ready
    db 0x74 db 31  # rel8 je local_sub
    add rax, rcx
    db 0xeb db 29  # rel8 jmp local_checked

:do_put
    db 0x41 db 0x8b db 0x3f  # mov edi,[r15] (low arena address)
    add r15, 8
    db 0xeb db 5  # rel8 jmp store_slot
:do_assign
    call captured
:store_slot
    mov rax, [r13-8]
    db 0x48 db 0x89 db 7  # mov [rdi], rax
:replace_local
    jmp return_or_replace

:local_sub
    sub rax, rcx
:local_checked
    jo arithmetic

# Keep the argument in RAX until we know whether a unary self call
# needs a frame. The compiler emits local arithmetic only for a formal,
# so [r14] is a checked closure, never the top-level sentinel. Compare
# the actual callee with it before following the code pointer.
    db 0x66 db 0x41 db 0x81 db 0x3f db 10 db 1  # cmp word [r15], CALL|1<<8
    db 0x75 db 162  # rel8 jne push_local
    db 0x41 db 0x8d db 0x75 db 0xf8  # lea esi,[r13-8] (callee)
    db 0x48 db 0x8b db 0x16  # mov rdx, [rsi]
    db 0x49 db 0x3b db 0x16  # cmp rdx, [r14]
    db 0x75 db 150  # rel8 jne push_local
    cmp r13, 0x2300000
    db 0x73 db 56  # rel8 jae stack_error
    db 0x8b db 0x52 db 7  # mov edx,[rdx+7] (low code pointer)
# Only consume CALL after matching both arity and the leading guard.
# Otherwise push the argument and let the regular call path check it.
    db 0x66 db 0x81 db 0x3a db 1 db 67  # cmp word [rdx],1 | LT_GUARD<<8
    db 0x75 db 131  # rel8 jne push_local
    cmp rsp, [r10-80]
    jb stack_error
    add r15, 2
# With one argument, the guarded slot is necessarily 0. A true
# comparison returns the argument without constructing a frame.
    cmp rax, [rdx+4]
    db 0x7c db 183  # rel8 jl replace_local
    db 0x83 db 0xc2 db 0x17  # add edx, 23
    mov [r13], rax
    add r13, 8
    jmp save_frame

# A final value need not occupy an extra slot. If the last available
# slot is already in use, allow only an immediate return to the caller.
:value_limit
    db 0x41 db 0x80 db 0x3f db 12  # cmp byte [r15],RET
    je return_value
:stack_error
    call fatal
    "stack limit" db 10 db 0

:do_write
    sub r13, 8
    call filename
    mov rax, [r13]
    call byte_length
    push rsi  # payload
    push rcx  # open clobbers rcx
    mov rdx, 493  # 0755
    db 0x8d db 0x72 db 84  # lea esi,[rdx+84] (0x241: WRONLY | CREAT | TRUNC)
    call open_path
    pop rdx
    pop rsi
    call write_all
    call close_fd
    jmp eq_result  # check_fd leaves ZF set after a successful close

# Assignment needs the value address in RDI. A zero link count uses
# the current frame, where the slot may be unboxed. Outer slots are
# always boxed. Leave their box in RAX for do_outer as well.
:captured
    db 0x49 db 0x0f db 0xb6 db 0x0f  # movzx rcx,byte [r15]
    movb rdi, [r15+1]
    add r15, 2
    db 0x85 db 0xc9  # test ecx,ecx
    db 0x74 db 27  # rel8 je frame_slot
    db 0x49 db 0x8b db 6  # mov rax, [r14]
:Llink
    db 0xff db 0xc9  # dec ecx
    db 0x74 db 5  # rel8 je Lcaptured
    db 0x8b db 0x40 db 15  # mov eax,[rax+15] (enclosing closure)
    db 0xeb db 247  # rel8 jmp Llink
:Lcaptured
    db 0x8b db 0x44 db 0xf8 db 23  # mov eax,[rax+rdi*8+23] (box)
:box_value
    db 0x8d db 0x78 db 0x07  # lea edi,[rax+7]
    ret

:local_slot
    db 0x49 db 0x0f db 0xb6 db 0x3f  # movzx rdi,byte [r15]
    inc r15
:frame_slot
    db 0x49 db 0x8d db 0x7c db 0xfe db 8  # lea rdi,[r14+rdi*8+8]
# The LEA at box_value preserves ZF for callers testing whether the
# slot was already boxed.
:box_slot
    db 0x48 db 0x8b db 7  # mov rax, [rdi]
    call kind
    cmp r11, 12
    db 0x74 db 226  # rel8 je box_value
:unboxed
    ret

:do_lambda
    db 0x49 db 0x8d db 0x5e db 8  # lea rbx,[r14+8]
    movb rbp, [r15+8]
    push rbp  # keep frame width across box allocations
    db 0x8d db 0x2c db 0xeb  # lea ebp,[rbx+rbp*8]
:box_more
    db 0x39 db 0xeb  # cmp ebx,ebp
    db 0x74 db 31  # rel8 je make_closure
    db 0x89 db 0xdf  # mov edi, ebx
    call box_slot
    db 0x74 db 17  # rel8 je box_next
    mov rax, 0x10c  # one-word box
    call alloc
    db 0x89 db 0xde  # mov esi,ebx (slot after collection)
    db 0x48 db 0xa5  # movsq (box payload)
    db 0x48 db 0x89 db 3  # mov [rbx], rax
:box_next
    db 0x83 db 0xc3 db 0x08  # add ebx, 8
    db 0xeb db 221  # rel8 jmp box_more
:make_closure
    pop rax  # frame width
    db 0x83 db 0xc0 db 0x02  # add eax, 2
    db 0xc1 db 0xe0 db 0x08  # shl eax, 8
    db 0xb0 db 10  # mov al, CLOSURE
    call alloc
    push rax
    db 0x49 db 0x8d db 0x47 db 9  # lea rax,[r15+9]
    db 0x48 db 0xab  # stosq
    pop rax
    mov rsi, r14
    db 0xff db 0xc9  # dec ecx (payload words minus IP)
    db 0xf3 db 0x48 db 0xa5  # rep movsq
    db 0x4d db 0x8b db 0x3f  # mov r15, [r15]
    jmp push_result

:do_call
:do_tail
    db 0x49 db 0x0f db 0xb6 db 0x0f  # movzx rcx,byte [r15]
    inc r15
    db 0x89 db 0xce  # mov esi,ecx (arity)
    neg rsi  # callee is one slot below the arguments
    db 0x49 db 0x8d db 0x74 db 0xf5 db 248  # lea rsi,[r13+rsi*8-8] (callee)
    db 0x48 db 0x8b db 0x16  # mov rdx, [rsi]
    db 0xf6 db 0xc2 db 1  # test dl,1
    db 0x74 db 85  # rel8 je not_callable
    cmp rdx, r10
    db 0x72 db 103  # rel8 jb Lprim_call
    db 0x80 db 0x7a db 0xff db 10  # cmp byte [rdx-1],CLOSURE
    db 0x75 db 74  # rel8 jne not_callable
    db 0x8b db 0x52 db 7  # mov edx,[rdx+7] (low code pointer)
    db 0x3a db 0x0a  # cmp cl,[rdx] (arity)
    db 0x75 db 72  # rel8 jne arity_error
    db 0x3c db 11  # cmp al,OP_tail
    db 0x74 db 19  # rel8 je Lreuse
    cmp rsp, [r10-80]  # guard
    jb stack_error
:save_frame
    push r15
    push r14
    mov r14, rsi
    db 0xeb db 19  # rel8 jmp Lenter
# Move callee and arguments together in ascending order. Source and
# destination may overlap when a tail call grows the frame.
:Lreuse
    mov rdi, r14
:Ltail_arg
    db 0x48 db 0x8b db 6  # mov rax, [rsi]
    db 0x83 db 0xc6 db 8  # add esi, 8
    db 0x48 db 0xab  # stosq
    cmp rsi, r13  # copy through the last argument
    db 0x72 db 243  # rel8 jb Ltail_arg
    mov r13, rdi
:Lenter
# Local equality and the leading type tests share one handler. The
# common path already dispatches local pair accesses directly.
    db 0x0f db 0xb6 db 0x42 db 1  # movzx eax,byte [rdx+1]
    db 0x4c db 0x8d db 0x7a db 2  # lea r15,[rdx+2]
    db 0x3c db 70  # cmp al,70 (first local predicate)
    db 0x73 db 8  # rel8 jae enter_predicate
    db 0x3c db 66  # cmp al,local_equal
    jne common
:enter_predicate
    jmp local_predicate
:not_callable
    jmp type_error
:arity_error
    call fatal
    "wrong arity" db 10 db 0

# An odd non-pointer here is either NIL, FALSE or TRUE (below CALL
# and TAIL), or a primitive tag (above both). Lglobal rejects special
# forms at compile time, and do_get rejects unbound cells.
:Lprim_call
    db 0x39 db 0xc2  # cmp edx,eax (tag vs CALL or TAIL)
    db 0x72 db 229  # rel8 jb not_callable
    db 0xd1 db 0xea  # shr edx,1
    db 0x3a db 0x8a dd 0x800300  # cmp cl,[arities+rdx]
    db 0x75 db 224  # rel8 jne arity_error
    db 0x89 db 0xf7  # mov edi, esi
    db 0x83 db 0xc6 db 0x08  # add esi, 8
    db 0xf3 db 0x48 db 0xa5  # rep movsq
    mov r13, rdi  # end of the shifted arguments, even at arity zero
    db 0x92  # xchg eax,edx (opcode)
    db 0xeb db 32  # rel8 jmp resume_table
:do_ret
    mov rax, [r13-8]
:return_value
    db 0x4d db 0x8d db 0x6e db 8  # lea r13,[r14+8]
    db 0x49 db 0x89 db 6  # mov [r14], rax
    pop r14
    pop r15
# Entry and returns may resume at top level without a saved frame.
# Keep this table dispatch distinct: the seed ELF audit tracks native
# stack slots up to each dispatch, including both pops above.
# A discarded call result needs no indirect branch to do_pop. Keep
# the next instruction on this same entry-safe dispatch path.
:resume_dispatch
    db 0x41 db 0x0f db 0xb6 db 7  # movzx eax,byte [r15]
    inc r15
    db 0x3c db 7  # cmp al,OP_pop
    db 0x75 db 6  # rel8 jne resume_table
    sub r13, 8
    db 0xeb db 239  # rel8 jmp resume_dispatch
:resume_table
    db 0x41 db 0xff db 0x24 db 0xc2  # jmp [r10+rax*8]

# Validate both fixnums once for arithmetic and ordered comparisons.
# Keep the opcode in EAX for comparisons. Arithmetic exchanges it with
# the left operand and checks overflow on the tagged result. Div/rem
# truncate toward zero before retagging.
:do_gt
:do_le
:do_ge
:do_lt
:do_add
:do_sub
:do_mul
:do_mod
:do_div
    sub r13, 8
    mov rdi, [r13-8]
    mov rcx, [r13]
    db 0x89 db 0xfa  # mov edx,edi
    db 9 db 0xca  # or edx,ecx
    db 0xd1 db 0xea  # shr edx,1 (CF set if either operand is odd)
    db 0x72 db 149  # rel8 jb not_callable
    db 0x3c db 18  # cmp al,OP_lt
    db 0x73 db 90  # rel8 jae ordered
    db 0x3c db 14  # cmp al,OP_sub
    db 0x48 db 0x97  # xchg rax,rdi (left operand, opcode)
    db 0x74 db 18  # rel8 je subtract
    db 0x77 db 21  # rel8 ja product
    add rax, rcx
:checked_result
    db 0x70 db 30  # rel8 jo arithmetic
:return_or_replace
    db 0x41 db 0x80 db 0x3f db 12  # cmp byte [r15],RET
    db 0x74 db 181  # rel8 je return_value
    jmp replace
:subtract
    sub rax, rcx
    db 0xeb db 238  # rel8 jmp checked_result
:product
    db 0x83 db 0xff db 15  # cmp edi,OP_mul
    db 0x77 db 32  # rel8 ja quotient
    sar rcx, 1
    imul rax, rcx
    db 0xeb db 224  # rel8 jmp checked_result
:arithmetic
    call fatal
    "arithmetic error" db 10 db 0
:quotient
    sar rcx, 1
    db 0x74 db 228  # rel8 je arithmetic
    sar rax, 1
    cqo
    idiv rcx
    db 0xd1 db 0xef  # shr edi,1 (only OP_mod is odd)
    db 0x73 db 2  # rel8 jae Lquotient
    db 0x48 db 0x92  # xchg rax,rdx (remainder)
:Lquotient
    add rax, rax
    db 0xeb db 177  # rel8 jmp checked_result
# On unequal operands, even opcodes (18,44) test less and odd ones
# (43,45) test greater. Set CF for a rejected comparison. On equal
# operands only 44 and 45 succeed.
:ordered
    cmp rdi, rcx
    db 0x74 db 10  # rel8 je ordered_equal
    db 0x7c db 2  # rel8 jl ordered_less
    db 0xff db 0xc0  # inc eax (invert bit zero)
:ordered_less
    db 0xd1 db 0xe8  # shr eax,1
:ordered_done
    db 0x19 db 0xc0  # sbb eax,eax (ZF set on success)
    db 0xeb db 39  # rel8 jmp eq_result
:ordered_equal
    db 0x3c db 44  # cmp al,OP_le
    db 0xeb db 248  # rel8 jmp ordered_done
# Dispatch zero-extends the opcode. Map null? (23) to NIL (1) and
# not (46) to FALSE (3) without another branch.
:do_not
:do_null
    db 0xc1 db 0xe8 db 4  # shr eax,4
    db 0x0c db 1  # or al,1
    db 0xeb db 8  # rel8 jmp compare_top
:do_equal
    sub r13, 8
    mov rax, [r13]
:compare_top
    cmp rax, [r13-8]
    db 0xeb db 14  # rel8 jmp eq_result
# Swap NUMBER and PAIR so 24..28 test kinds 0,2,4,6,8.
:do_number
:do_pair
    db 0x34 db 1  # xor al,1 (24 and 25 exchange places)
:do_symbol
:do_is_bytes
:do_is_vector
    db 0x8d db 0x54 db 0x00 db 0xd0  # lea edx,[rax+rax-48]
    call top_kind
    cmp r11, rdx
# The local handlers already consume a following JF or push a boolean.
# Drop the operand slot with LEA so the comparison flags survive.
:eq_result
    db 0x4d db 0x8d db 0x6d db 0xf8  # lea r13,[r13-8]
    jmp predicate

:do_cons
    db 0x66 db 0xb8 db 2 db 2  # mov ax,0x202 (dispatch cleared the upper bits)
    call alloc
    sub r13, 8
    db 0x41 db 0x8d db 0x75 db 0xf8  # lea esi,[r13-8] (car above cdr)
    db 0x48 db 0xa5  # movsq (car)
    db 0x48 db 0xa5  # movsq (cdr)
:value_done
    jmp replace

# Check the left bytevector on the stack before the right one in RAX.
# Return the two payloads in RDI and RSI and their lengths in EDX and ECX.
:byte_args
    push rax
    call top_byte_length
    db 0x89 db 0xf7  # mov edi,esi
    db 0x89 db 0xca  # mov edx,ecx
    pop rax
    db 0xeb db 103  # rel8 jmp byte_length

:do_vector
    db 0xb2 db 8  # mov dl, VECTOR
    db 0xeb db 2  # rel8 jmp Lallocate
:do_bytes
    db 0xb2 db 6  # mov dl, BYTES
:Lallocate
    call unsigned_size
    db 0x48 db 0x3d dd 16777215  # cmp rax, 16777215 (24-bit count limit)
    db 0x77 db 116  # rel8 ja bounds
    shl rax, 8
    db 0x88 db 0xd0  # mov al,dl
    call alloc
    push rax  # preserve the result while clearing the payload
    db 0x31 db 0xc0  # xor eax, eax
    db 0xf3 db 0x48 db 0xab  # rep stosq
    pop rax
    db 0xeb db 199  # rel8 jmp value_done

# Odd opcodes select car. The low 32 bits of the scaled index then
# subtract eight from the cdr offset. The result is an arena address.
# Setters (47,48) store first, then load the same field as readers
# (21,22) to return the assigned value.
:do_setcar
:do_setcdr
    sub r13, 8
:do_car
:do_cdr
    db 0x92  # xchg eax,edx (opcode)
    db 0xd1 db 0xea  # shr edx,1
    db 0x19 db 0xc9  # sbb ecx,ecx (-1 for car, 0 for cdr)
    call top_kind
    db 0x75 db 114  # rel8 jne type_error
    db 0x8d db 0x4c db 0xc8 db 0x0f  # lea ecx,[rax+rcx*8+15]
    db 0x80 db 0xfa db 11  # cmp dl,11 (shifted opcode)
    db 0x76 db 7  # rel8 jbe load_field
    mov rax, [r13]
    db 0x48 db 0x89 db 1  # mov [rcx], rax
:load_field
    db 0x48 db 0x8b db 1  # mov rax, [rcx]
    db 0xeb db 162  # rel8 jmp value_done

# Hash interned symbols into 1024 slots for Lisp-side associative maps.
# Symbols do not move. The caller must still compare keys on collision.
:do_slot
:do_symbytes
    db 0x92  # xchg eax,edx (opcode)
    call top_symbol
    db 0x75 db 85  # rel8 jne type_error
    db 0x80 db 0xfa db 54  # cmp dl,symbol->bytes
    db 0x74 db 97  # rel8 je symbol_name
# Address bits 5..14 are the slot. Leave bit zero clear for the fixnum tag.
    db 0xc1 db 0xe8 db 4  # shr eax, 4
    db 0x25 dd 2046  # and eax, 2046
    db 0xeb db 139  # rel8 jmp value_done

# Return the payload in RSI and its untagged length in ECX. Preserve RAX.
:top_byte_length
    mov rax, [r13-8]
:byte_length
    call kind
    cmp r11, 6  # BYTES
    db 0x75 db 55  # rel8 jne type_error
# Tagged pointers already skip the kind byte. All counts fit in 32 bits.
    db 0x8b db 0x08  # mov ecx,[rax]
    db 0x8d db 0x70 db 0x07  # lea esi,[rax+7]
    ret

# Return an untagged byte in rdx and preserve the Lisp result in rax.
:checked_byte
    db 0x89 db 0xc2  # mov edx,eax (range checked at full width below)
    db 0xd1 db 0xea  # shr edx,1
    db 0x72 db 43  # rel8 jb type_error
    db 0x48 db 0x3d dd 510  # cmp rax,510 (tagged 255)
    db 0x77 db 1  # rel8 ja bounds
    ret

:bounds
    call fatal
    "index or size out of bounds" db 10 db 0

:type_error
    call fatal
    "wrong type" db 10 db 0

:symbol_name
    db 0x8b db 0x08  # mov ecx,[rax]
    db 0x8d db 0x78 db 0x17  # lea edi,[rax+23] (nonmoving name)
    db 0xeb db 87  # rel8 jmp Lcopy_bytes

# Both operations take a bytevector and two fixnums. The second fixnum
# can be negative data for a store. A negative upper bound for a slice
# fails the unsigned length check at slice_range.
:do_store_le
    sub r13, 8  # additional width argument
:do_slice
    sub r13, 16
    db 0x95  # xchg eax,ebp (opcode)
    call top_byte_length
    mov rdi, [r13]
    db 0x48 db 0xd1 db 0xef  # shr rdi, 1
    db 0x72 db 209  # rel8 jb type_error
    mov rdx, [r13+8]
    sar rdx, 1
    db 0x72 db 200  # rel8 jb type_error
    db 0x83 db 0xfd db 50  # cmp ebp,bytes-slice
    db 0x74 db 61  # rel8 je slice_range
# Validate the entire 0..8 byte range before mutation. Negative branch
# displacements are sign-extended. Discard high bits beyond the width.
    mov rbp, [r13+16]
    db 0x48 db 0xd1 db 0xed  # shr rbp, 1
    db 0x72 db 186  # rel8 jb type_error
    cmp rbp, 8
    db 0x77 db 146  # rel8 ja bounds
    db 0x48 db 0x8d db 4 db 0x2f  # lea rax,[rdi+rbp]
    cmp rax, rcx
    db 0x77 db 137  # rel8 ja bounds
# The stack already stores words little-endian. Copy only the checked
# low bytes. No allocation or VM call can occur with the word on RSP.
    db 0x01 db 0xf7  # add edi,esi (payload plus offset)
    db 0x89 db 0xe9  # mov ecx,ebp
    db 0x01 db 0xc0  # add eax,eax (tag the bounded end offset)
    push rdx
    push rsp
    pop rsi
    db 0xf3 db 0xa4  # rep movsb
    pop rdx
    db 0xeb db 109  # rel8 jmp sequence_value

# Two short jumps keep bad_operand in reach of the index checks.
:sequence_type_error
    db 0xeb db 155  # rel8 jmp type_error

# Require a fixnum. Each caller checks an unsigned bound, so a negative
# size fails and a negative argv index produces the missing value.
:unsigned_size
    mov rax, [r13-8]
    db 0x48 db 0xd1 db 0xe8  # shr rax,1
    db 0x72 db 146  # rel8 jb type_error
    ret

# Nonmoving sources pass their address directly. Slices enter the
# same copy loop with a reloaded, possibly moved source.
:Lcopy_bytes
    call alloc_bytes
:copy_payload
    db 0xf3 db 0xa4  # rep movsb
    db 0x88 db 0x0f  # mov [rdi],cl (NUL after rep movsb)
    db 0xeb db 86  # rel8 jmp sequence_value

# Copy [lo,hi); reload source after allocation in case GC moved it.
:slice_range
    cmp rdx, rcx
    db 0x77 db 111  # rel8 ja bad_index
    sub rdx, rdi
    db 0x72 db 106  # rel8 jb bad_index
    db 0x89 db 0xd1  # mov ecx, edx
    call alloc_bytes
    add rsi, [r13-8]
    db 0x83 db 0xc6 db 0x07  # add esi, 7
    db 0xeb db 224  # rel8 jmp copy_payload

# Only NIL terminates assq. Both misses and missing arguments return #f.
:assq_tag
    db 0xff db 0xc9  # dec ecx (NIL = 1)
    db 0x75 db 58  # rel8 jne bad_operand
:no_match
    sub r13, 8
    jmp predicate_false

# Keep the full-width key in RDX. The spine and entry must be pairs.
# As in a NIL test, the low 32 bits reject every fixnum and retain
# the entire pointer for each valid pair.
:do_assq
    sub r13, 8
    mov rdx, [r13-8]
    db 0x41 db 0x8b db 0x4d db 0  # mov ecx,[r13]
:assq_more
    cmp rcx, r10
    db 0x72 db 226  # rel8 jb assq_tag
    db 0xf6 db 0xc1 db 1  # test cl,1
    db 0x74 db 27  # rel8 je bad_operand
    db 0x80 db 0x79 db 0xff db 2  # cmp byte [rcx-1],PAIR
    db 0x75 db 21  # rel8 jne bad_operand
    db 0x8b db 0x41 db 7  # mov eax,[rcx+7]
    db 0x8b db 0x49 db 15  # mov ecx,[rcx+15]
    call kind
    db 0x75 db 8  # rel8 jne bad_operand
    cmp rdx, [rax+7]
    db 0x75 db 221  # rel8 jne assq_more
:sequence_value
    db 0xeb db 23  # rel8 jmp sequence_result

:bad_operand
    db 0xeb db 143  # rel8 jmp sequence_type_error

# Only bytes and vectors have kinds in 6..8. Bit 1 in the opcode
# selects a range of 0 (bytes-len, 49) or 2 (length, 35) above BYTES.
:do_blen
:do_length
    db 0x24 db 2  # and al,2 (permitted kind range)
    db 0x92  # xchg eax,edx
    call top_kind
    db 0x41 db 0x83 db 0xeb db 6  # sub r11d,BYTES
    db 0x41 db 0x38 db 0xd3  # cmp r11b,dl
    db 0x77 db 237  # rel8 ja bad_operand
    db 0x8b db 0  # mov eax,[rax]
:tagged_length
    db 0x01 db 0xc0  # add eax,eax
:sequence_result
    jmp replace

:bad_index
    jmp bounds

# (bytes-copy! dst offset src) returns offset+length. Aliasing is
# harmless: an entire self-copy fits only at offset zero.
:do_copy
    sub r13, 16
    mov rax, [r13+8]
    call byte_args
    mov rax, [r13]
    db 0x48 db 0xd1 db 0xe8  # shr rax, 1
    db 0x72 db 201  # rel8 jb bad_operand
    db 0x01 db 0xc7  # add edi,eax
# Check the full untagged offset before using the destination address.
    add rax, rcx
    cmp rax, rdx
    db 0x77 db 219  # rel8 ja bad_index
    db 0xf3 db 0xa4  # rep movsb
    db 0xeb db 208  # rel8 jmp tagged_length

# Vector ref/set are opcodes 30/31; byte ref/set are 33/34. Collapse
# operands and validate the container and index before either access.
:do_bset
:do_vset
    sub r13, 8
:do_bref
:do_vref
    db 0xb2 db 8  # mov dl,VECTOR
    db 0x3c db 31  # cmp al,31
    db 0x76 db 2  # rel8 jbe index
    db 0xb2 db 6  # mov dl,BYTES
:index
    db 0x97  # xchg eax,edi (preserve the opcode across top_kind)
    sub r13, 8
    call top_kind
    db 0x41 db 0x38 db 0xd3  # cmp r11b,dl
    db 0x75 db 160  # rel8 jne bad_operand
    db 0x8b db 0x08  # mov ecx,[rax]
    db 0x97  # xchg eax,edi (save the object pointer and recover the opcode)
    mov rsi, [r13]
    db 0x48 db 0xd1 db 0xee  # shr rsi, 1
    db 0x72 db 148  # rel8 jb bad_operand
    cmp rsi, rcx
    db 0x73 db 171  # rel8 jae bad_index
    db 0x3c db 0x1f  # cmp al,31 (vector-set!)
    db 0x77 db 18  # rel8 ja byte_index
    db 0x72 db 9  # rel8 jb load_vector
# A set returns the newly stored value, just as a reference would.
    mov rax, [r13+8]
    db 0x48 db 0x89 db 0x44 db 0xf7 db 7  # mov [rdi+rsi*8+7], rax
:load_vector
    db 0x48 db 0x8b db 0x44 db 0xf7 db 7  # mov rax, [rdi+rsi*8+7]
:vector_done
    db 0xeb db 144  # rel8 jmp sequence_result

:byte_index
    db 0x01 db 0xfe  # add esi, edi
    db 0x3c db 0x22  # cmp al,34 (bytes-set!)
    db 0x74 db 6  # rel8 je store_byte
    db 0x0f db 0xb6 db 0x46 db 7  # movzx eax,byte [rsi+7]
    db 0xeb db 130  # rel8 jmp tagged_length

:store_byte
    mov rax, [r13+8]
    call checked_byte
    db 0x88 db 0x56 db 7  # mov [rsi+7],dl
    db 0xeb db 228  # rel8 jmp vector_done

:Ldecimal
    sar rax, 1
    db 0x7d db 12  # rel8 jge Lpositive
    neg rax
    push rax
    db 0xb0 db 45  # mov al,'-'
    call char
    pop rax
:Lpositive
    mov rsi, 0x821020  # number+32
    push rsi  # end of the digit buffer
    db 0x6a db 10  # push 10
    pop rdi
:Ldigits
    db 0x31 db 0xd2  # xor edx, edx
    db 0x48 db 0xf7 db 0xf7  # div rdi
    db 0x80 db 0xc2 db 0x30  # add dl,48
    db 0xff db 0xce  # dec esi
    db 0x88 db 0x16  # mov byte [rsi], dl
    test rax, rax
    db 0x75 db 239  # rel8 jne Ldigits
    pop rdx  # end of digit buffer
    db 0x29 db 0xf2  # sub edx, esi
# Fall through both the stdout and write_all entries. Other display
# paths can reach stdout directly or via the short jump at display_count.
:stdout
    db 0x6a db 1  # push 1
    pop rdi
# Share the short-transfer loop for input and output. R8D is the
# syscall number (0 read, 1 write). Advance RSI at full width since
# single-character writes can point into the native stack. Each read
# that fills the requested count ends with a subtraction without borrow.
:write_all
    db 0x85 db 0xd2  # test edx,edx
    db 0x74 db 25  # rel8 je transfer_done
    db 0x6a db 1  # push SYS_write
    pop r8
:transfer
    db 0x44 db 0x89 db 0xc0  # mov eax,r8d
    syscall
    db 0x83 db 0xf8 db 0xfc  # cmp eax,-EINTR
    db 0x74 db 246  # rel8 je transfer
    db 0x85 db 0xc0  # test eax,eax
    db 0x7e db 8  # rel8 jle exhausted
    add rsi, rax
    db 0x29 db 0xc2  # sub edx,eax
    db 0x75 db 235  # rel8 jne transfer
:transfer_done
    ret
:exhausted
    db 0x44 db 0x09 db 0xc0  # or eax,r8d (only EOF on read succeeds)
    jne io_error
    db 0xf9  # stc (EOF)
    ret

:display
    cmp rsp, [r10-80]  # guard
    jb stack_error
    db 0xa8 db 1  # test al,1
    db 0x74 db 152  # rel8 je Ldecimal
# NIL, FALSE and TRUE index the three two-byte strings before func_text.
    lea rsi, func_text  # shared base of the display strings
    cmp rax, r10
    db 0x73 db 12  # rel8 jae display_object
    db 0x3c db 5  # cmp al,TRUE (all immediates fit)
    db 0x77 db 38  # rel8 ja Lprocedure
    db 0x8d db 0x74 db 0x06 db 249  # lea esi,[rsi+rax-7] (nil_text + tag - 1)
    db 0x6a db 2  # push 2
    db 0xeb db 32  # rel8 jmp display_count
:display_object
# Display cannot allocate or run VM code. Complement the kind of each
# pair or vector on the active path. A signed comparison detects either
# mark. The ordinary pair check also rejects a marked cdr, so it goes
# through display as a dotted tail instead of extending the loop.
    db 0x8b db 0x10  # mov edx,[rax] (count)
    db 0x97  # xchg eax,edi (object)
    db 0x8a db 0x47 db 255  # mov al,[rdi-1] (kind)
    db 0x3c db 2  # cmp al,PAIR
    db 0x7c db 75  # rel8 jl show_cycle
    db 0x74 db 80  # rel8 je Lprint_pair
    db 0x3c db 8  # cmp al,VECTOR
    db 0x77 db 14  # rel8 ja Lprocedure
    db 0x8d db 0x77 db 7  # lea esi,[rdi+7] (payload, preserving ZF)
    db 0x74 db 14  # rel8 je Lprint_vector
    db 0x3c db 6  # cmp al,BYTES
    db 0x74 db 149  # rel8 je stdout
:Lname
    db 0x83 db 0xc6 db 16  # add esi,16 (only SYMBOL remains)
    db 0xeb db 144  # rel8 jmp stdout
:Lprocedure
    db 0x6a db 12  # push 12
:display_count
    pop rdx
    db 0xeb db 139  # rel8 jmp stdout

:Lprint_vector
    db 0xf6 db 0x56 db 248  # not byte [rsi-8]
    push rbx
    push rbp
    db 0x89 db 0xf3  # mov ebx,esi (fixed payload base)
    db 0x31 db 0xed  # xor ebp,ebp (element index)
    db 0x66 db 0xb8 db 35 db 40  # mov ax,'#('
    call chars
:Lvec_more
# The mark changes only the kind, not the vector length.
    db 0x3b db 0x6b db 249  # cmp ebp,[rbx-7]
    db 0x73 db 22  # rel8 jae Lvec_done
    db 0x85 db 0xed  # test ebp,ebp
    db 0x74 db 5  # rel8 je Lvec_item
    call space
:Lvec_item
    db 0x48 db 0x8b db 4 db 0xeb  # mov rax,[rbx+rbp*8]
    call display
    db 0xff db 0xc5  # inc ebp
    db 0xeb db 229  # rel8 jmp Lvec_more
:Lvec_done
    db 0xf6 db 0x53 db 248  # not byte [rbx-8]
    db 0xeb db 91  # rel8 jmp close_sequence
:show_cycle
    db 0x83 db 0xc6 db 12  # add esi,12 (cycle_text)
    db 0x6a db 8  # push 8
    db 0xeb db 196  # rel8 jmp display_count
:Lprint_pair
    push rbx
    push rbp
    push rsp
    pop rbp
    db 0x89 db 0xfb  # mov ebx,edi (pair pointer)
    db 0xb0 db 40  # mov al, character
    call char
:Lprint_item
    cmp rsp, [r10-80]  # guard
    jb stack_error
    push rbx
    db 0xf6 db 0x53 db 255  # not byte [rbx-1]
    mov rax, [rbx+7]
    call display
    mov rbx, [rbx+15]
    db 0x83 db 0xfb db 1  # cmp ebx,NIL
    db 0x74 db 30  # rel8 je unmark_pairs
    call space
    db 0x89 db 0xd8  # mov eax,ebx (only testing the pair tag)
    call kind
    db 0x74 db 210  # rel8 je Lprint_item
:Ldotted
    db 0x66 db 0xb8 db 46 db 32  # mov ax,'. '
    call chars
    push rbx
    pop rax
    call display
:unmark_pairs
    pop rbx
    db 0xf6 db 0x53 db 255  # not byte [rbx-1]
    cmp rsp, rbp
    db 0x72 db 247  # rel8 jb unmark_pairs
:close_sequence
    pop rbp
    pop rbx
    db 0xb0 db 41  # mov al, character
:char
    db 0x6a db 1  # push 1
    db 0xeb db 2  # rel8 jmp char_count
:chars
    db 0x6a db 2  # push 2
:char_count
    pop rdx
    push rax
    push rsp
    pop rsi
    call stdout
    pop rcx  # discard the characters, preserving the write result
    ret

:space
    db 0xb0 db 32  # mov al, character
    db 0xeb db 235  # rel8 jmp char

:prefix "lisp0: "
:nil_text "()#f#t"
:func_text "#<procedure>"
:cycle_text "#<cycle>"

# The order and lengths of the names before quote determine its
# address at read_ready. Each row gives opcode, spelling and arity.
# Start at opcode 13 and advance after each name. Encode a reset as
# 128 + opcode (128 ends the stream). Reuse a prefix of 5..7 characters
# from the previous name by emitting its length. Append the remaining
# ASCII characters and the arity (0..4). Aliases keep the original arity.
#
# Group vector-, bytes-, symbol- and read- names to reuse prefixes.
# Codes 10..31 are consecutive letters a..v. Codes 0..8 index the
# nine bytes at builtins. For any other byte emit code 9 and append
# that byte to exceptions, in order. Pack five-bit codes low bit first.
# Rows show completed bytes, with zero padding only on the final row.
:exceptions
    "+*/%<" db 7 db 3 db 163 db 7 db 147 db 147 db 160 db 3
    "w><>" db 5 db 3 db 3 ">" db 7 db 4 db 5 "1" db 128

:builtins
    db 1 db 2 "-y?" db 0 "!=" db 6
    db 0x29  # 13 + 2
    db 0x88  # 14 - 2
    db 0x90  # 15 * 2
    db 0x42 db 0x0a  # 16 / 2
    db 0x29  # 17 % 2
    db 0xa4  # 18 < 2
    db 0x70  # 19 = 2
    db 0x02 db 0xc3 db 0x97  # 20 cons 2
    db 0x07 db 0xa6 db 0x36  # 21 car 1
    db 0x60 db 0x6d  # 22 cdr 1
    db 0x83 db 0xeb db 0x6b db 0x25  # 23 null? 1
    db 0x20 db 0x2b db 0xb9 db 0x09  # 24 pair? 1
    db 0xb8 db 0xde db 0x2e db 0xb7 db 0x09  # 25 number? 1
    db 0xe0 db 0xc3 db 0x2e db 0x5c db 0x09  # 26 symbol? 1
    db 0x58 db 0xa3 db 0x3b db 0x4e  # 27 bytes? 1
    db 0xc0 db 0x77 db 0xac db 0xe3 db 0x4d  # 28 vector? 1
    db 0x00 db 0x02  # 29 vector 1
    db 0x48 db 0x6c db 0xf7  # 30 vector-ref 2
    db 0x42 db 0xe2 db 0xae db 0x9b  # 31 vector-set! 3
    db 0x94 db 0x52 db 0x75 db 0x17  # 35 vector-len 1
    db 0x24 db 0xa7 db 0x49  # 19 eq? 2
    db 0x48 db 0xe7  # 19 == 2
    db 0x84 db 0x64 db 0x15 db 0x75 db 0x62 db 0x8d db 0xee db 0x38  # 32 make-bytes 1
    db 0x58 db 0xa3 db 0x3b db 0x2e db 0xb6 db 0x7b  # 33 bytes-ref 2
    db 0x01 db 0x71 db 0xd7 db 0x4d  # 34 bytes-set! 3
    db 0xaa db 0xee db 0xc2 db 0x1e  # 35 length 1
    db 0xc1 db 0x76 db 0xaa db 0x89 db 0x27 db 0xab db 0x03  # 36 read-file 1
    db 0x69 db 0xcb db 0xee db 0xc4 db 0x93 db 0xd5  # 37 write-file 2
    db 0x05 db 0xb5 db 0xe1 db 0x07  # 38 argv 1
    db 0x79 db 0xcb db 0xdb  # 39 print 1
    db 0xc1 db 0x76 db 0xaa  # 40 read 1
    db 0x01 db 0x67 db 0x65 db 0x17 db 0x6b db 0x74 db 0x07  # 41 emit-byte 1
    db 0x20 db 0x2b  # 42 gc 0
    db 0x29  # 43 > 2
    db 0xa4 db 0x13  # 44 <= 2
    db 0xd2 db 0x09  # 45 >= 2
    db 0x17 db 0x77  # 46 not 1
    db 0xc0 db 0x5d db 0x17 db 0x4c db 0x6d db 0x13  # 47 set-car! 2
    db 0x52 db 0xdb db 0x26  # 48 set-cdr! 2
    db 0xac db 0xd1 db 0x1d db 0x17 db 0xd5 db 0x5d  # 49 bytes-len 1
    db 0x80 db 0x78 db 0x95 db 0xcc  # 50 bytes-slice 3
    db 0x25 db 0xe4 db 0x34 db 0x09  # 51 bytes-eq? 2
    db 0x88 db 0xe1 db 0x3c db 0x4c  # 52 bytes-copy! 3
    db 0x72 db 0x7b db 0xe3 db 0x0d  # 53 error 1
    db 0xf8 db 0xb0 db 0x0b db 0x57 db 0x91 db 0xd6 db 0xe8 db 0x8e  # 54 symbol->bytes 1
    db 0x83 db 0xc4 db 0x2b db 0xee  # 55 symbol-slot 1
    db 0x80 db 0x77 db 0xbc db 0x9d db 0xa8 db 0xce  # 56 store-le! 4
    db 0x24 db 0xc5 db 0xb9 db 0x0e  # 57 assq 2
    db 0xdb db 0xa9 db 0x26 db 0x54 db 0xad db 0xe2 db 0x6d db 0x6c db 0xc5 db 0x1a db 0xdd db 0x71  # 58 read-all-from-bytes 1
    db 0x90 db 0x78 db 0x02  # 59 read-s1 1
    db 0xda db 0xe3 db 0xee  # 60 quote 0
    db 0x4a db 0x73 db 0x4f db 0x5e db 0x57  # 61 define 0
    db 0xe4 db 0x2b  # 62 if 0
    db 0xcb db 0x41 db 0x79  # 63 begin 0
    db 0x4b db 0x55 db 0x76 db 0x35 db 0x55  # 64 lambda 0
    db 0xaa db 0xeb  # 65 let 0
    db 0x85 db 0xbb db 0x6e  # 66 set! 0
    db 0x4a db 0x02  # end

# Each little-endian word counts back from its own first byte.
# verify_seed reassembles the symbolic targets in the back16 annotations
# using ordinary near jumps and checks all 73 distances independently.
# Run python3 test/reference/test_lisp0.py to report replacement rows.
:handler_table
    db 0x68 db 0x11  # back16 do_end  0 end
    db 0x9a db 0x08  # back16 do_const  1 const
    db 0x03 db 0x09  # back16 do_get  2 get
    db 0x75 db 0x07  # back16 do_put  3 put
    db 0x97 db 0x08  # back16 do_local  4 local
    db 0x3e db 0x09  # back16 do_outer  5 outer
    db 0x7f db 0x06  # back16 do_lambda  6 lambda
    db 0x1a db 0x09  # back16 do_pop  7 pop
    db 0x39 db 0x09  # back16 do_jmp  8 jmp
    db 0x2f db 0x09  # back16 do_jf  9 jf
    db 0x31 db 0x06  # back16 do_call  10 call
    db 0x33 db 0x06  # back16 do_tail  11 tail
    db 0x94 db 0x05  # back16 do_ret  12 ret
    db 0x72 db 0x05  # back16 do_add  13 +
    db 0x74 db 0x05  # back16 do_sub  14 -
    db 0x76 db 0x05  # back16 do_mul  15 *
    db 0x78 db 0x05  # back16 do_div  16 /
    db 0x7a db 0x05  # back16 do_mod  17 %
    db 0x7c db 0x05  # back16 do_lt  18 <
    db 0xf2 db 0x04  # back16 do_equal  19 =
    db 0xcf db 0x04  # back16 do_cons  20 cons
    db 0x7f db 0x04  # back16 do_car  21 car
    db 0x81 db 0x04  # back16 do_cdr  22 cdr
    db 0x01 db 0x05  # back16 do_null  23 null?
    db 0xee db 0x04  # back16 do_pair  24 pair?
    db 0xf0 db 0x04  # back16 do_number  25 number?
    db 0xf0 db 0x04  # back16 do_symbol  26 symbol?
    db 0xf2 db 0x04  # back16 do_is_bytes  27 bytes?
    db 0xf4 db 0x04  # back16 do_is_vector  28 vector?
    db 0xba db 0x04  # back16 do_vector  29 vector
    db 0xf8 db 0x02  # back16 do_vref  30 vector-ref
    db 0xfe db 0x02  # back16 do_vset  31 vector-set!
    db 0xbc db 0x04  # back16 do_bytes  32 make-bytes
    db 0xfe db 0x02  # back16 do_bref  33 bytes-ref
    db 0x04 db 0x03  # back16 do_bset  34 bytes-set!
    db 0x49 db 0x03  # back16 do_length  35 length
    db 0x57 db 0x0e  # back16 do_read  36 read-file
    db 0x2f db 0x07  # back16 do_write  37 write-file
    db 0x8c db 0x0e  # back16 do_argv  38 argv
    db 0x0e db 0x08  # back16 do_print  39 print
    db 0x38 db 0x0e  # back16 do_parse  40 read
    db 0x74 db 0x0a  # back16 do_emit  41 emit-byte
    db 0x02 db 0x08  # back16 do_gc  42 gc
    db 0xae db 0x05  # back16 do_gt  43 >
    db 0xb0 db 0x05  # back16 do_le  44 <=
    db 0xb2 db 0x05  # back16 do_ge  45 >=
    db 0x2f db 0x05  # back16 do_not  46 not
    db 0xb7 db 0x04  # back16 do_setcar  47 set-car!
    db 0xb9 db 0x04  # back16 do_setcdr  48 set-cdr!
    db 0x65 db 0x03  # back16 do_blen  49 bytes-len
    db 0x1f db 0x04  # back16 do_slice  50 bytes-slice
    db 0xd6 db 0x0a  # back16 do_beq  51 bytes-eq?
    db 0x4c db 0x03  # back16 do_copy  52 bytes-copy!
    db 0x43 db 0x08  # back16 do_error  53 error
    db 0xa0 db 0x04  # back16 do_symbytes  54 symbol->bytes
    db 0xa2 db 0x04  # back16 do_slot  55 symbol-slot
    db 0x2f db 0x04  # back16 do_store_le  56 store-le!
    db 0xa8 db 0x03  # back16 do_assq  57 assq
    db 0x5c db 0x0e  # back16 do_all  58 read-all-from-bytes
    db 0x5e db 0x0e  # back16 do_all  59 read-s1
# Fused local operations use the primitive opcode plus 47. Slots for
# unfused operations also hold assignment, capture and the LT guard.
    db 0x09 db 0x08  # back16 local_math  60 +
    db 0x0b db 0x08  # back16 local_math  61 -
    db 0xe2 db 0x07  # back16 do_assign  62 lexical assignment
    db 0xba db 0x08  # back16 captured_local  63 possibly boxed local
    db 0x04 db 0x10  # back16 syntax  64 unused
    db 0x13 db 0x08  # back16 local_lt  65 <
    db 0xb6 db 0x08  # back16 local_equal  66 =
    db 0x17 db 0x08  # back16 local_lt  67 guarded <
    db 0xfa db 0x08  # back16 local_car  68 car
    db 0xfc db 0x08  # back16 local_cdr  69 cdr
    db 0xbe db 0x08  # back16 local_predicate  70 null?
    db 0xc0 db 0x08  # back16 local_predicate  71 pair?
    db 0xc2 db 0x08  # back16 local_predicate  72 number?
