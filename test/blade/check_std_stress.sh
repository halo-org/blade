#!/bin/sh
# Compare the complete deterministic transcript, never the timings.
set -eu
case $0 in */*) . "${0%/*}/check_common.sh" ;; *) . ./check_common.sh ;; esac
check_root
if [ "$#" -eq 0 ]; then
    boot=build
    ./bootstrap.sh "$boot"
elif [ "$#" -eq 2 ] && [ "$1" = --built ]; then
    boot=$2
else
    printf 'usage: %s [--built DIR]\n' "$0" >&2
    exit 2
fi

check_workspace "$boot/std-stress.XXXXXXXX"
suite=test/blade/std_stress.blade
"$boot/blade_rel" fmt "$suite" >"$d/fmt"
cmp "$suite" "$d/fmt"
set -- src/std/linux.blade src/std/io.blade src/std/fd_io.blade src/std/ct.blade src/std/sha256.blade \
    src/std/hmac.blade src/std/chacha20.blade src/std/slab.blade src/std/ring.blade \
    src/std/sort.blade
"$boot/blade_rel" core "$@" "$suite"
# An ordinary caller of the same XOR API does not establish a public
# counter. Require refusal before accepting either positive transcript.
bin=$boot
while IFS= read -r line; do
    case $line in
        *'(first-stream hash.data nonce msg '*)
            line='      (assert (chacha20-xor hash.data 1 nonce msg (window checked 1 n)))' ;;
    esac
    printf '%s\n' "$line"
done <"$suite" >"$d/mixed.blade"
control() {
    fresh_build "$d/mixed" "$boot/blade1" --mode=dev "$@"
    verify_both 8 "$d/mixed"
    reject_release "$boot/blade_rel" "$d/rejected" "$@"
}
control "$@" "$d/mixed.blade"
for mode in dev release; do
    case $mode in dev) cc=$boot/blade1 ;; release) cc=$boot/blade_rel ;; esac
    case $mode in dev) flag=--mode=dev ;; release) flag=build ;; esac
    fresh_build "$d/$mode" "$cc" "$flag" "$@" "$suite"
    verify_both 0 "$d/$mode"
    printf '%s ' "$mode"
    "$d/$mode" >"$d/$mode.data" 2>"$d/rates" || {
        cat "$d/rates" >&2
        printf 'Failed %s standard library stress test\n' "$mode" >&2
        exit 1
    }
    cat "$d/rates"
done
cmp "$d/dev.data" "$d/release.data"
IFS= read -r cases <"$d/dev.data"
case $cases in ''|0*|*[!0-9]*) echo 'Missing stress case count' >&2; exit 1 ;; esac
bytes=$(wc -c <"$d/dev.data")
printf 'stress_cases=%s transcript_bytes=%s\n' "$cases" "$bytes"
