#!/bin/bash
# Compare the interpreter's stdout with a native run of each exact input.
set -euo pipefail
export LC_ALL=C
case $0 in */*) cd "${0%/*}/../.." ;; esac
[[ -x build/blade_rel ]] || ./bootstrap.sh build
d=$(mktemp -d build/sim.XXXXXXXX)
trap 'rm -rf "$d"' EXIT
src=test/blade/verify_seed.blade
build/blade_rel check "$src"
build/blade_rel fmt "$src" | cmp - "$src"
build/blade_rel audit "$src" >"$d/audit"
build/blade_rel --mode=release "$src" -o "$d/sim"
rounds=1
case ${1:-} in
    --bench) rounds=11 ;;
    '') ;;
    *) echo 'usage: check_verify_seed.sh [--bench]' >&2; exit 1 ;;
esac

trace() {
    local name=$1 image=$2 input=$3 expected=$4 peak=$5
    local i instructions stack touch undefined output ns key value count=0
    local -a samples
    "$image" <"$input" >"$d/native"
    cmp "$d/native" "$expected"
    for ((i=0; i<rounds; i++)); do
        "$d/sim" "$image" "$input" >"$d/guest" 2>"$d/stats" || {
            printf "%s\n" "$(<"$d/stats")" >&2; exit 1;
        }
        cmp "$d/native" "$d/guest"
        instructions= stack= touch= undefined= output= ns=
        while IFS='=' read -r key value; do
            [[ $value =~ ^[0-9]+$ ]]
            case $key in
                instructions|stack|touch|undefined|output|ns) printf -v "$key" %s "$value" ;;
                *) exit 1 ;;
            esac
        done <"$d/stats"
        [[ $stack == "$peak" && $touch == "$peak" && $undefined == 0 ]]
        [[ $output == "$(wc -c <"$expected")" && $instructions -gt 0 && $ns -gt 0 ]]
        (( count == 0 || count == instructions ))
        count=$instructions
        samples+=("$ns")
    done
    # Nanoseconds cover the guest execution loop, not file setup or cmp.
    if ((rounds > 1)); then
        mapfile -t samples < <(printf "%s\n" "${samples[@]}" | sort -n)
    fi
    printf '%s instructions=%d stack=%d touch=%d undefined=%d bytes=%d samples=%d median_ns=%d\n' \
        "$name" "$count" "$stack" "$touch" "$undefined" "$output" "$rounds" "${samples[rounds/2]}"
}

[[ $(wc -c <build/hex0) == 265 && $(wc -c <build/asm0) == 1433 ]]
trace hex_self build/hex0 seed/hex0.hex build/hex0 16392
trace hex_asm build/hex0 seed/asm0.hex build/asm0 16392
build/asm0 <test/fixtures/fib.asm >"$d/fib"
trace asm_fib build/asm0 test/fixtures/fib.asm "$d/fib" 48
chmod +x "$d/guest"
[[ $(printf '10\n' | "$d/guest") == 'fib(10) = 55 (0x37)' ]]
trace asm_lisp build/asm0 lisp/lisp0.asm build/lisp0 56

# Do not execute the altered ELF files. A zero counter alone cannot distinguish
# real flag tracking from a model that assigns arbitrary bits to unknown flags.
# Use the bootstrapped VM to edit bytes, without cp/dd on PATH.
printf '%s\n' '(define b (read-file "build/hex0"))
(store-le! b (read (argv 1)) (read (argv 2)) (read (argv 3)))
(write-file (argv 4) b)' >"$d/edit.lisp"
undefined_read() {
    local rc=0
    build/lisp0 "$d/edit.lisp" "$@" "$d/adjusted"
    "$d/sim" "$d/adjusted" seed/hex0.hex >"$d/out" 2>"$d/err" || rc=$?
    [[ $rc == 65 && ! -s $d/out ]]
    grep -qx 'undefined=1' "$d/err"
}
undefined_read 0x78 0x0074 2       # JZ at entry
undefined_read 0x78 0x0072c0ff 4   # INC preserves unknown CF
undefined_read 0x78 0x0014 2       # ADC consumes CF
undefined_read 0x78 0x0074e3f748 5 # MUL leaves ZF undefined
undefined_read 0xbb 0x70 1         # SHL by 4 leaves OF undefined
echo 'traces=4 undefined_flag_controls=5'
