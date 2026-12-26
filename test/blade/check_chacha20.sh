#!/bin/sh
# Cold bootstrap by default. Reuse an existing fixed point with --built DIR.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
. test/blade/check_common.sh
boot=
trace_only=0
while [ "$#" -gt 0 ]; do
    case $1 in
        --built) shift; boot=${1:?missing bootstrap directory} ;;
        --ct-trace) trace_only=1 ;;
        *) printf 'usage: %s [--built DIR] [--ct-trace]\n' "$0" >&2; exit 2 ;;
    esac
    shift
done
umask 077
d=build/chacha20.$$
mkdir -p build
mkdir "$d"
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
if [ -z "$boot" ]; then
    boot=$d/boot
    ./bootstrap.sh "$boot"
fi
cmp "$boot/blade1" "$boot/blade2"
cmp "$boot/blade_rel" "$boot/blade_rel2"
lib=src/std/chacha20.blade
test=test/blade/std_chacha20.blade
entry=test/blade/ct_verify_chacha20.blade
for file in "$lib" "$test" "$entry"; do
    "$boot/blade_rel" fmt "$file" >"$d/fmt"
    cmp "$file" "$d/fmt"
done
"$boot/blade_rel" check "$lib" "$test"
"$boot/blade_rel" core "$lib" "$test"
"$boot/blade_rel" audit "$lib" "$test" >"$d/rel.audit"
"$boot/blade1" audit "$lib" "$test" >"$d/dev.audit"
cmp "$d/dev.audit" "$d/rel.audit"

# Only CT callers can establish public arguments across a native call.
# The RFC runner makes calls from ordinary test code. The closed entry
# calls all six APIs with public positions and initial counters.
verify() {
    for verifier in "$boot/blade1" "$boot/blade_rel"; do
        rc=0
        "$verifier" verify "$2" || rc=$?
        if [ "$rc" != "$1" ]; then
            echo "$verifier verify $2: expected $1, got $rc" >&2
            exit 1
        fi
    done
    printf 'chacha20_%s_verify_exit=%d\n' "$3" "$rc"
}

if [ "$trace_only" -eq 0 ]; then
    for mode in dev release; do
        case $mode in dev) cc=$boot/blade1 ;; release) cc=$boot/blade_rel ;; esac
        "$cc" --mode="$mode" --nonfunc "$lib" "$test" -o "$d/$mode"
        "$d/$mode"
        verify 8 "$d/$mode" "${mode}_rfc"
        printf '%s rfc8439_vectors=6 edge_lengths=130 tamper_bits=1136\n' "$mode"

        "$cc" --mode="$mode" --nonfunc "$lib" "$entry" -o "$d/proof"
        verify 0 "$d/proof" "$mode"
        "$d/proof"
        printf '%s chacha20_ct_verifiers=2\n' "$mode"
    done
    "$boot/blade_rel" build --nonfunc "$lib" "$entry" -o "$d/audited"
    verify 0 "$d/audited" audited
    "$d/audited"
fi

# --ct-trace compares native trace mode's predicate and memory-index events,
# not elapsed times. Only the public length may change the trace.
"$boot/blade_rel" --mode=trace --nonfunc "$lib" "$test" -o "$d/trace"
compare_trace() {
    "$d/trace" "$@" 2>"$d/other"
    cmp "$d/ref.$n" "$d/other"
    comparisons=$((comparisons + 1))
}
k1=aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa
k2=BBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB
left= right= last=0 comparisons=0
for n in 0 1 15 16 17 63 64 65 129; do
    while [ "$last" -lt "$n" ]; do
        left=${left}a right=${right}Z last=$((last + 1))
    done
    "$d/trace" "$k1" "$left" 0 2>"$d/ref.$n"
    [ -s "$d/ref.$n" ]
    if [ "$n" -ne 0 ]; then
        expect_miss "missing public-length trace variation at $n bytes" cmp -s "$d/ref.0" "$d/ref.$n"
    fi
    compare_trace "$k2" "$left" 0
    if [ "$n" -gt 0 ]; then compare_trace "$k1" "$right" 0; fi
    compare_trace "$k2" "$right" 1
done
printf 'ct_trace_pairs=%d\n' "$comparisons"
