#!/bin/sh
# Compare the interpreter's stdout with a native run of each exact input.
set -eu
case $0 in */*) . "${0%/*}/check_common.sh" ;; *) . ./check_common.sh ;; esac
check_root
rounds=1
if [ "${1:-}" = --bench ]; then rounds=11; shift; fi
if [ "$#" -gt 1 ]; then echo 'usage: check_verify_seed.sh [--bench] [bootstrap-directory]' >&2; exit 1; fi
bin=${1:-build}
[ -x "$bin/blade_rel" ] || ./bootstrap.sh "$bin"
check_workspace "$bin/sim.XXXXXXXX"
src=test/blade/verify_seed.blade
"$bin/blade_rel" check "$src"
"$bin/blade_rel" fmt "$src" >"$d/fmt"
cmp "$d/fmt" "$src"
"$bin/blade_rel" audit "$src" >"$d/audit"
"$bin/blade_rel" --mode=release "$src" -o "$d/sim"

# One or eleven observations; avoid depending on an external sort.
median() {
    for sample do
        lower=0 higher=0
        for other do
            if [ "$other" -lt "$sample" ]; then lower=$((lower+1)); fi
            if [ "$other" -gt "$sample" ]; then higher=$((higher+1)); fi
        done
        if [ $((lower*2)) -lt "$#" ] && [ $((higher*2)) -lt "$#" ]; then
            printf '%s\n' "$sample"; return
        fi
    done
    exit 1
}
# Verify short branches against their symbolic targets without parsing
# instruction lengths. Prefix the unchanged layout with a checker that
# compares each encoded jump to a pair of asm0-resolved addresses.
check_rel8() (
    set -f
    n=0
    while IFS= read -r line; do
        case $line in
            *'# rel8 '*)
                set -- $line
                [ "$1 $3 $5 $6" = 'db db # rel8' ] || exit 1
                case $7 in
                    jo) op=112 ;; jb) op=114 ;; jae) op=115 ;;
                    je) op=116 ;; jne) op=117 ;; jbe) op=118 ;; ja) op=119 ;;
                    js) op=120 ;; jns) op=121 ;; jl) op=124 ;; jge) op=125 ;;
                    jle) op=126 ;; jg) op=127 ;; jmp) op=235 ;; *) exit 1 ;;
                esac
                n=$((n+1))
                printf ':site_%d\n' "$n"
                msg="bad rel8 #$n: $7 $8"
                printf ':msg_%d "%s" db 10\n' "$n" "$msg" >&4
                printf 'lea rsi, msg_%d mov r8, %d\n' "$n" "$((${#msg}+1))" >&3
                printf 'lea rax, site_%d lea rdx, %s mov rbx, %d call check_rel8\n' \
                    "$n" "$8" "$op" >&3
                ;;
        esac
        printf '%s\n' "$line"
    done <lisp/lisp0.asm >"$d/body" 3>"$d/prefix" 4>"$d/errors"
    [ "$n" -gt 0 ]
    {
        cat "$d/prefix"
        printf '%s\n' 'xor rdi, rdi' ':exit_rel8 mov rax, 60 syscall' \
            ':check_rel8 movb rcx, [rax] cmp rcx, rbx jne bad_rel8' \
            'movb rcx, [rax+1] shl rcx, 56 sar rcx, 56' \
            'add rax, 2 add rax, rcx cmp rax, rdx je valid_rel8' \
            ':bad_rel8 mov rdi, 2 mov rdx, r8 mov rax, 1 syscall' \
            'mov rdi, 1 jmp exit_rel8' ':valid_rel8 ret'
        cat "$d/errors" "$d/body"
    } >"$d/check.asm"
    "$bin/asm0" <"$d/check.asm" >"$d/layout"
    chmod +x "$d/layout"
    "$d/layout"
    printf 'rel8_checked=%d\n' "$n"
)
check_rel8

# Read the simulator report in wire order. Missing, duplicated and
# malformed counters must not be mistaken for a successful replay.
metric() {
    IFS= read -r line
    value=${line#*=}
    [ "$line" = "$1=$value" ]
    case $value in ''|0?*|*[!0-9]*) exit 1 ;; esac
}
trace() {
    name=$1 image=$2 input=$3 expected=$4 peak=$5 count=${6:-0}
    "$image" <"$input" >"$d/native"
    cmp "$d/native" "$expected"
    size=$(wc -c <"$expected")
    set --
    while [ "$#" -lt "$rounds" ]; do
        "$d/sim" "$image" "$input" >"$d/guest" 2>"$d/stats" || {
            cat "$d/stats" >&2; exit 1
        }
        cmp "$d/native" "$d/guest"
        {
            metric instructions; instructions=$value; [ "$instructions" -gt 0 ]
            metric stack; stack=$value; [ "$stack" = "$peak" ]
            metric touch; touch=$value; [ "$touch" = "$peak" ]
            metric undefined; undefined=$value; [ "$undefined" = 0 ]
            metric output; output=$value; [ "$output" = "$size" ]
            metric ns; ns=$value; [ "$ns" -gt 0 ]
            if IFS= read -r extra || [ -n "$extra" ]; then exit 1; fi
        } <"$d/stats"
        [ "$count" = 0 ] || [ "$count" = "$instructions" ]
        count=$instructions
        set -- "$@" "$ns"
    done
    # Nanoseconds cover guest execution only, not file setup or cmp.
    mid=$(median "$@")
    printf '%s instructions=%d stack=%d touch=%d undefined=%d bytes=%d samples=%d median_ns=%d\n' \
        "$name" "$count" "$stack" "$touch" "$undefined" "$output" "$rounds" "$mid"
}

expect_output 257 wc -c <"$bin/hex0"
expect_output 1283 wc -c <"$bin/asm0"
trace hex_self "$bin/hex0" seed/hex0.hex "$bin/hex0" 16392
trace hex_asm "$bin/hex0" seed/asm0.hex "$bin/asm0" 16392
"$bin/asm0" <test/fixtures/fib.asm >"$d/fib"
trace asm_fib "$bin/asm0" test/fixtures/fib.asm "$d/fib" 48
chmod +x "$d/guest"
expect_output 'fib(10) = 55 (0x37)' "$d/guest" <<EOF
10
EOF
trace asm_lisp "$bin/asm0" lisp/lisp0.asm "$bin/lisp0" 48

# Replay the assembler over the independent 39-mnemonic, backward-call and
# boundary encodings. A common native/guest encoding error must fail cmp too.
"$bin/blade_rel" --mode=release test/blade/seed_check.blade -o "$d/gen"
for pair in aA bB cC; do
    "$d/gen" "${pair%?}" >"$d/vector"
    "$d/gen" "${pair#?}" >"$d/expected"
    trace "asm_$pair" "$bin/asm0" "$d/vector" "$d/expected" 48
done
# C executes both signed rel8 endpoints and a rel32 call. A displacement
# off by one into the NOP padding may still exit zero, but not in ten steps.
cp "$d/guest" "$d/limits"
chmod +x "$d/limits"
: >"$d/empty"
trace branch_limits "$d/limits" "$d/empty" "$d/empty" 520 10

# Every branch must skip a three-byte INC or the guest exits nonzero.
# INC/DEC preserve carry, a zero shift preserves ZF, SHR by one defines
# overflow, and signed JGE must compare SF with OF after ADD overflows.
"$bin/asm0" >"$d/flags" <<'EOF'
mov rdi,0 mov rax,0 sub rax,1 inc rax
db 0x72 db 3 inc rdi
shl rax,0 db 0x74 db 3 inc rdi
dec rax db 0x72 db 3 inc rdi
mov rax,0x8000000000000000 shr rax,1
db 0x70 db 3 inc rdi
mov rax,0x7fffffffffffffff add rax,1
db 0x7d db 3 inc rdi
mov rax,60 syscall
EOF
chmod +x "$d/flags"
trace defined_flags "$d/flags" "$d/empty" "$d/empty" 0 17

# Replay the digit loop through its final byte without a delimiter. Compare
# its payload independently, including both limits and a mixed-case literal.
printf '%s' 'db 000000000001 dd 0xaBcDeF01 dq 18446744073709551615 dq -0x8000000000000000 mov r15,0xABCdEFFF11112222' >"$d/numbers"
"$bin/asm0" <"$d/numbers" >"$d/numelf"
trace asm_numbers "$bin/asm0" "$d/numbers" "$d/numelf" 40
"$bin/hex0" >"$d/payload" <<EOF
01 01efcdab ffffffffffffffff 0000000000000080 49bf22221111ffefcdab
EOF
dd if="$d/numelf" of="$d/actual" bs=1 skip=120 2>/dev/null
cmp "$d/payload" "$d/actual"
# Reject overflowing products, then overflowing addition with a valid product.
for v in 0x10000000000000000 18446744073709551620 18446744073709551616 0x. 0x_ 0xg 0xZ 0x0_1; do
    rc=0
    printf 'dq %s\n' "$v" >"$d/input"
    "$bin/asm0" <"$d/input" >"$d/out" || rc=$?
    [ "$rc" -eq 1 ] && [ ! -s "$d/out" ] || { echo "bad numeral accepted: $v" >&2; exit 1; }
done
printf '%s\n' 'asm_numeric_rejections=8'

# Never execute the altered images. Only the guest instruction changes.
# A zero counter alone cannot distinguish real flag tracking from a model
# that assigns arbitrary bits to unknown flags.
undefined_flag_controls=0
undefined_read() {
    rc=0
    cat "$bin/hex0" >"$d/adjusted"
    "$bin/hex0" >"$d/op" <<EOF
$2
EOF
    dd if="$d/op" of="$d/adjusted" bs=1 seek="$(($1))" conv=notrunc 2>/dev/null
    "$d/sim" "$d/adjusted" seed/hex0.hex >"$d/out" 2>"$d/err" || rc=$?
    [ "$rc" = 65 ]; [ ! -s "$d/out" ]
    expect_output 'undefined=1' grep '^undefined=' "$d/err"
    expect_output "pc=$((0x400000 + $1 + $3))" grep '^pc=' "$d/err"
    undefined_flag_controls=$((undefined_flag_controls + 1))
}
# Patch position, bytes, offset of the first invalid flag read.
undefined_read 0x78 7400 0             # JZ at entry
undefined_read 0x78 ffc07200 2         # INC preserves unknown CF
undefined_read 0x78 1401 0             # ADC consumes CF
undefined_read 0x78 48f7e37400 3       # MUL leaves ZF undefined
undefined_read 0xb5 70 0               # SHL by 4 leaves OF undefined
undefined_read 0x78 ffc87300 2         # DEC preserves unknown CF
undefined_read 0x78 48c1e0007400 4     # SHL by zero preserves unknown ZF
undefined_read 0x78 c0e0087300 3       # SHL byte by 8 leaves CF undefined
undefined_read 0x78 48c1e0027c00 4     # JL needs OF as well as SF
undefined_read 0x78 48f7e37700 3       # JA needs ZF as well as CF
undefined_read 0x78 48f7e37800 3       # JS needs SF after MUL
undefined_read 0x78 31c04889e60f057400 7  # SYSCALL clobbers known flags
undefined_read 0x78 31c00fbae50378 6   # BT leaves SF undefined
undefined_read 0x78 31c0480fbae93f70 7 # BTS leaves OF undefined
undefined_read 0x78 31c0486bc92774 6   # IMUL leaves ZF undefined
printf 'undefined_flag_controls=%d\n' "$undefined_flag_controls"
