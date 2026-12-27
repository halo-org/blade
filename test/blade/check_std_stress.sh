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
set -- src/std/system/linux.blade src/std/encoding/io.blade src/std/system/fd_io.blade src/std/core/ct.blade src/std/crypto/sha256.blade \
    src/std/crypto/hmac.blade src/std/crypto/chacha20.blade src/std/collections/slab.blade src/std/collections/ring.blade \
    src/std/collections/sort.blade "$suite"
"$boot/blade_rel" core "$@"
for mode in dev release; do
    case $mode in dev) cc=$boot/blade1 ;; release) cc=$boot/blade_rel ;; esac
    fresh_build "$d/$mode" "$cc" --mode="$mode" "$@"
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
