# ELF64 executable. The one RX segment includes both headers.
7f "ELF" 02010100 @0
0200 3e00 $1 &start ^phdr @0 $0
4000 3800 0100 0000 0000 0000
:phdr
$1 $5 @0 @400000 @0 ^end ^end @1000

:start
6a01 58          # rax = write
50 5f            # rdi = stdout
488d35 %message  # lea rsi,[rip+message]
6a0e 5a          # rdx = 14
0f05             # syscall
31ff             # xor edi,edi
6a3c 58          # rax = exit
0f05             # syscall
:message "Hello, Blade!" 0a
:end
