#!/bin/sh
# Compare the interpreter's stdout with a native run of each exact input.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
rounds=1
if [ "${1:-}" = --bench ]; then rounds=11; shift; fi
if [ "$#" -gt 1 ]; then echo 'usage: check_verify_seed.sh [--bench] [bootstrap-directory]' >&2; exit 1; fi
bin=${1:-build}
[ -x "$bin/blade_rel" ] || ./bootstrap.sh "$bin"
d=$(mktemp -d "$bin/sim.XXXXXXXX")
trap 'rm -rf "$d"' 0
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
trace() {
    name=$1 image=$2 input=$3 expected=$4 peak=$5 count=0
    "$image" <"$input" >"$d/native"
    cmp "$d/native" "$expected"
    set --
    while [ "$#" -lt "$rounds" ]; do
        "$d/sim" "$image" "$input" >"$d/guest" 2>"$d/stats" || {
            cat "$d/stats" >&2; exit 1
        }
        cmp "$d/native" "$d/guest"
        instructions= stack= touch= undefined= output= ns=
        while IFS='=' read -r key value; do
            case $value in ''|*[!0-9]*) exit 1;; esac
            case $key in
                instructions) instructions=$value;; stack) stack=$value;; touch) touch=$value;;
                undefined) undefined=$value;; output) output=$value;; ns) ns=$value;;
                *) exit 1;;
            esac
        done <"$d/stats"
        [ "$stack" = "$peak" ]; [ "$touch" = "$peak" ]; [ "$undefined" = 0 ]
        [ "$output" -eq "$(wc -c <"$expected")" ]; [ "$instructions" -gt 0 ]; [ "$ns" -gt 0 ]
        [ "$count" = 0 ] || [ "$count" = "$instructions" ]
        count=$instructions
        set -- "$@" "$ns"
    done
    # Nanoseconds cover guest execution only, not file setup or cmp.
    mid=$(median "$@")
    printf '%s instructions=%d stack=%d touch=%d undefined=%d bytes=%d samples=%d median_ns=%d\n' \
        "$name" "$count" "$stack" "$touch" "$undefined" "$output" "$rounds" "$mid"
}

[ "$(wc -c <"$bin/hex0")" -eq 261 ]; [ "$(wc -c <"$bin/asm0")" -eq 1338 ]
trace hex_self "$bin/hex0" seed/hex0.hex "$bin/hex0" 16392
trace hex_asm "$bin/hex0" seed/asm0.hex "$bin/asm0" 16392
"$bin/asm0" <test/fixtures/fib.asm >"$d/fib"
trace asm_fib "$bin/asm0" test/fixtures/fib.asm "$d/fib" 56
chmod +x "$d/guest"
answer=$(printf '10\n' | "$d/guest")
[ "$answer" = 'fib(10) = 55 (0x37)' ]
trace asm_lisp "$bin/asm0" lisp/lisp0.asm "$bin/lisp0" 64

# Never execute the altered images. Only the guest instruction changes.
# A zero counter alone cannot distinguish real flag tracking from a model
# that assigns arbitrary bits to unknown flags.
undefined_read() {
    rc=0
    cat "$bin/hex0" >"$d/adjusted"
    printf '%s\n' "$2" | "$bin/hex0" >"$d/op"
    dd if="$d/op" of="$d/adjusted" bs=1 seek="$(($1))" conv=notrunc 2>/dev/null
    "$d/sim" "$d/adjusted" seed/hex0.hex >"$d/out" 2>"$d/err" || rc=$?
    [ "$rc" = 65 ]; [ ! -s "$d/out" ]
    grep -qx 'undefined=1' "$d/err"
}
undefined_read 0x78 7400         # JZ at entry
undefined_read 0x78 ffc07200     # INC preserves unknown CF
undefined_read 0x78 1401         # ADC consumes CF
undefined_read 0x78 48f7e37400   # MUL leaves ZF undefined
undefined_read 0xb7 70           # SHL by 4 leaves OF undefined
echo 'undefined_flag_controls=5'
