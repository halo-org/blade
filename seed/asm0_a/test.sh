#!/bin/bash
# Run with no arguments, or supply a different hex0.hex to test that root.
set -euo pipefail
export LC_ALL=C
src=$(dirname "$0")
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT

# Compact copy of hex0_a for testing this variant in isolation.
if (( $# )); then
    cp -- "$1" "$d/hex0.hex"
else
    cat >"$d/hex0.hex" <<'SEED'
7f454c4602010100000000000000000002003e00010000007800400000000000
4000000000000000000000000000000000000000400038000100000000000000
0100000005000000000000000000000000004000000000000000000000000000
de00000000000000de0000000000000000100000000000006a015a89d3545e31
c088c731ff89f80f0539f87c4a74408a063c0a74ea3c0d74e684ff75e63c2374
e03c3b74dc3c2074da2c093c0376d42c273c09760a0c202c313c05771a040ac0
e3048d1c0373bc881e89d389d7ebb685ff75b038d3740289d76a3c580f05
SEED
fi
hex=$(sed 's/[#;].*//' "$d/hex0.hex" | tr -d '[:space:]')
printf '%b' "$(sed 's/../\\x&/g' <<<"$hex")" >"$d/hex0"
chmod +x "$d/hex0"
"$d/hex0" <"$d/hex0.hex" >"$d/check"
cmp "$d/hex0" "$d/check"
"$d/hex0" <"$src/asm0.hex" >"$d/asm0"
chmod +x "$d/asm0"

# Replace all hardcoded displacements and ELF fields with symbolic fixups.
sed -E 's/[[:xdigit:]]* *#=([^ ]+)/ \1/' "$src/asm0.hex" >"$d/self.asm"
"$d/asm0" <"$d/self.asm" >"$d/check"
cmp "$d/asm0" "$d/check"
"$d/asm0" <"$src/hello.asm" >"$d/hello"
chmod +x "$d/hello"
"$d/hello" >"$d/check"
printf 'Hello, Blade!\n' | cmp - "$d/check"

# Check exact bytes, including short branch limits and two colliding names.
check() {
    printf '%s' "$1" | "$d/asm0" >"$d/check"
    printf '%b' "$2" | cmp - "$d/check"
}
check '' ''
check '0afF $11223344 @fEdCbA9876543210#end' '\x0a\xff\x44\x33\x22\x11\x10\x32\x54\x76\x98\xba\xdc\xfe'
check '"#;" 22 "" ;comment' '#;"'
check ':x %y 90 :y %x' '\x01\0\0\0\x90\xf7\xff\xff\xff'
check ':aB 00 :ba <aB <ba <aB' '\0\xfe\xfe\xfc'
check ':x 90 ^x &x' '\x90\0\0\0\0\0\0\0\0\0\0@\0\0\0\0\0'
pad=$(printf '%0127d' 0)
check "<x \"$pad\" :x" "\x7f$pad"
check ":x \"$pad\" <x" "$pad\x80"
printf '"a\0b"' | "$d/asm0" >"$d/check"
printf 'a\0b' | cmp - "$d/check"

# Errors must not leak a valid-looking prefix to stdout.
reject() {
    local status=0
    "$d/asm0" >"$d/check" || status=$?
    [[ $status == "$1" && ! -s "$d/check" ]] || {
        echo "expected failure $1 and no output, got status $status" >&2
        exit 1
    }
}
for bad in 0 '0g' '"open' '$' '@' '$fffffffff' '@10000000000000000' : % '<' '&' '^'; do
    reject 1 <<<"ff $bad"
done
printf '00\0ff' | reject 1
reject 2 <<<'00 %absent'
reject 3 <<<'00 :x :x'
reject 4 <<<"<x \"$pad!\" :x"
reject 4 <<<":x \"$pad!\" <x"
reject 5 <"$d"
status=0
"$d/asm0" <<<"ff" >/dev/full || status=$?
[[ $status == 5 ]]

# Force hash chains with more forward references than buckets, via pipes.
awk 'BEGIN {
    for (i=0; i<100000; i++) printf ":L%d <L%d\n", i, i+1
    print ":L100000"
}' | "$d/asm0" | cmp - <(head -c 100000 /dev/zero)

# 4 MiB minus one byte is the largest accepted input. Maximal expansion.
awk 'BEGIN {for (i=0; i<1398101; i++) printf "@0 "}' >"$d/large"
"$d/asm0" <"$d/large" | cmp - <(head -c 11184808 /dev/zero)
printf ' ' >>"$d/large"
reject 1 <"$d/large"

echo "asm0_binary_bytes=$(wc -c <"$d/asm0")"
echo "asm0_source_lines=$(wc -l <"$src/asm0.hex")"
echo "hello_elf_bytes=$(wc -c <"$d/hello")"
# Mean wall time including launch, input redirection and output to /dev/null.
runs=500
start=$(date +%s%N)
for ((i=0; i<runs; i++)); do
    "$d/asm0" <"$src/hello.asm" >/dev/null
done
ns=$(( $(date +%s%N) - start ))
awk -v ns="$ns" -v runs="$runs" 'BEGIN {printf "sample_assemble_ms=%.6f\n", ns / runs / 1e6}'
