#!/bin/sh
set -eu
for image in hello.elf fib.elf sum.elf; do
    readelf -hW -lW "$image" > "$image.info"
    grep -Eq 'Class: +ELF64' "$image.info"
    grep -Eq 'Data: +.*little endian' "$image.info"
    grep -Eq 'Type: +EXEC' "$image.info"
    grep -Eq 'Machine: +AArch64' "$image.info"
    grep -Eq 'Entry point address: +0x400078$' "$image.info"
    grep -Eq 'Number of program headers: +1$' "$image.info"
    size=$(printf '0x%06x' "$(wc -c < "$image")")
    grep -Eq "LOAD +0x0+ +0x0*400000 +0x0*400000 +$size +$size +R E +0x10000$" "$image.info"
    chmod +x "$image"
done
