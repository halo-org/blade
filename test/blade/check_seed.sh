#!/bin/sh
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../..";; *) cd ../..;; esac
[ -x build/blade_rel ] && [ -x build/hex0 ] && [ -x build/asm0 ] || ./bootstrap.sh build
umask 077
d=build/seed-check.$$
mkdir "$d"
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
build/blade_rel --mode=release test/blade/seed_check.blade -o "$d/gen"

checks=0
check() {
    want=$1 out=$2 status=0
    shift 2
    "$@" >"$out" 2>"$d/err" || status=$?
    checks=$((checks + 1))
    if [ "$status" -ne "$want" ] || [ -s "$d/err" ]; then
        printf 'seed check %d (%s): expected exit %d and no stderr, got %d\n' \
            "$checks" "$*" "$want" "$status" >&2
        exit 1
    fi
}
reject() {
    seed=$1
    shift
    for input do
        printf '%b' "$input" >"$d/input"
        check 1 "$d/out" "$seed" <"$d/input"
        [ ! -s "$d/out" ]
    done
}

check 0 "$d/hex0" build/hex0 <seed/hex0.hex
cmp build/hex0 "$d/hex0"
chmod +x "$d/hex0"
check 0 "$d/asm0" "$d/hex0" <seed/asm0.hex
cmp build/asm0 "$d/asm0"
chmod +x "$d/asm0"
"$d/gen" h >"$d/input"
"$d/gen" H >"$d/want"
check 0 "$d/out" "$d/hex0" <"$d/input"
cmp "$d/want" "$d/out"
reject "$d/hex0" '?' 'Fz' '0' '0;ignored' '# dead\nc' '\000'
# Invalid input must still flush every complete byte before the error.
printf '\240' >"$d/want"
for input in 'a0B' 'A0#dead\nz'; do
    printf '%b' "$input" >"$d/input"
    check 1 "$d/out" "$d/hex0" <"$d/input"
    cmp "$d/want" "$d/out"
done
hex=$checks

assemble() {
    "$d/gen" "$1" >"$d/input"
    "$d/gen" "$2" >"$d/want"
    check 0 "$d/native" "$d/asm0" <"$d/input"
    cmp "$d/want" "$d/native"
    chmod +x "$d/native"
}
native() {
    result=$1
    shift
    check "$result" "$d/out" "$d/native" "$@"
    [ ! -s "$d/out" ]
}
assemble a A
native 98
native 96 a
native 93 a b
assemble b B
native 42
assemble c C
native 0
reject "$d/asm0" '' 'nop' 'ret0' 'MOV rax,1' 'push r16' 'pop RAX' 'mov r8z,rdx' \
    'mov rax,r00' 'inc rspx' 'lea rax,undefined' ':L ret :L' 'jmp missing' \
    'mov rax,[rsp-2147483649]' 'shr rdx,64' 'db 256' 'dq 0x' 'dd 0x_' 'db .' 'dq 0xG'
# An error after a valid instruction must still publish no ELF prefix.
reject "$d/asm0" 'ret mov rax,-9223372036854775809' 'ret mov rbx,18446744073709551616' \
    'ret movb rax,[rsp+2147483648]' 'ret movb [r8-2147483649],rsi' \
    'ret test rax,0xffffffff' 'ret or r10,2147483648' 'ret sub r14,-2147483649' \
    'ret shl r13,64' 'ret shr r14,-1' 'ret sar r15,0x40' 'ret db -1' 'ret dd -1' \
    'ret dq +1' 'ret jmp :' 'ret call ;missing' 'ret dq 0x10000000000000000'
printf 'seed_checks=%d hex0_checks=%d asm0_checks=%d mnemonics=39 native_runs=5\n' \
    "$checks" "$hex" "$((checks - hex))"
