#!/bin/sh
# Compare the complete deterministic transcript, never the timings.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
if [ "$#" -eq 0 ]; then
    boot=build
    ./bootstrap.sh "$boot"
elif [ "$#" -eq 2 ] && [ "$1" = --built ]; then
    boot=$2
else
    printf 'usage: %s [--built DIR]\n' "$0" >&2
    exit 2
fi

d=$(mktemp -d build/std-stress.XXXXXXXX)
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
suite=test/blade/std_stress.blade
"$boot/blade_rel" fmt "$suite" >"$d/fmt"
cmp "$suite" "$d/fmt"
set -- src/std/linux.blade src/std/io.blade src/std/fd_io.blade src/std/ct.blade src/std/sha256.blade \
    src/std/hmac.blade src/std/chacha20.blade src/std/slab.blade src/std/ring.blade \
    src/std/sort.blade "$suite"
"$boot/blade_rel" core "$@"
for mode in dev release; do
    case $mode in dev) cc=$boot/blade1 ;; release) cc=$boot/blade_rel ;; esac
    "$cc" --mode="$mode" "$@" -o "$d/$mode"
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
printf 'stress_cases=%s transcript_bytes=%s\n' "$cases" "$(wc -c <"$d/dev.data")"
