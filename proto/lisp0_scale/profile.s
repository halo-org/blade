.bss
.balign 8
gc_count:    .skip 8
gc_elapsed:  .skip 8
gc_max:      .skip 8
gc_started:  .skip 8
heap_max:    .skip 8
interns:     .skip 8
probes:      .skip 8
stamp:       .skip 16
.section .rodata
smaps: .asciz "/proc/self/smaps_rollup"
.text

# Allocation only advances r12; sampling at collections and termination
# captures the maximum bytes allocated in a single active semispace.
peak:
    mov rax, r12
    sub rax, [active]
    cmp rax, [heap_max]
    jbe .Lnot_higher
    mov [heap_max], rax
.Lnot_higher:
    ret

clock_ns:
    mov eax, 228                    # clock_gettime(CLOCK_MONOTONIC)
    mov edi, 1
    mov esi, offset stamp
    syscall
    test rax, rax
    js io_error
    imul rax, [stamp], 1000000000
    add rax, [stamp+8]
    ret
before_gc:
    call peak
    inc qword ptr [gc_count]
    call clock_ns
    mov [gc_started], rax
    ret
after_gc:
    call clock_ns
    sub rax, [gc_started]
    add [gc_elapsed], rax
    cmp rax, [gc_max]
    jbe .Lnot_longer
    mov [gc_max], rax
.Lnot_longer:
    ret

.macro metric counter
    mov rax, [\counter]
    add rax, rax
    call display
    mov al, 10
    call char
.endm
report:
    call peak
    metric gc_count
    metric gc_elapsed
    metric gc_max
    metric heap_max
    metric interns
    metric probes
    # No unmap/madvise in Lisp0. Read this process's resident pages after
    # compilation, not the parent's pre-exec high-water mark from wait4.
    mov edi, offset smaps
    call read_path
    mov esi, offset input
    mov rdx, rcx
    jmp stdout
