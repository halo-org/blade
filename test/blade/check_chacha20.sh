#!/bin/sh
# Cold bootstrap by default. Reuse an existing fixed point with --built DIR.
set -eu
case $0 in */*) . "${0%/*}/check_common.sh" ;; *) . ./check_common.sh ;; esac
check_root
bin=
trace_only=0
while [ "$#" -gt 0 ]; do
    case $1 in
        --built) shift; bin=${1:?missing bootstrap directory} ;;
        --ct-trace) trace_only=1 ;;
        *) printf 'usage: %s [--built DIR] [--ct-trace]\n' "$0" >&2; exit 2 ;;
    esac
    shift
done
check_workspace
if [ -z "$bin" ]; then
    bin=$d/boot
    ./bootstrap.sh "$bin"
fi
cmp "$bin/blade1" "$bin/blade2"
cmp "$bin/blade_rel" "$bin/blade_rel2"
lib=src/std/chacha20.blade
test=test/blade/std_chacha20.blade
entry=test/blade/ct_verify_chacha20.blade
for file in "$lib" "$test" "$entry"; do
    "$bin/blade_rel" fmt "$file" >"$d/fmt"
    cmp "$file" "$d/fmt"
done
"$bin/blade_rel" check "$lib" "$test"
"$bin/blade_rel" core "$lib" "$test"
"$bin/blade_rel" audit "$lib" "$test" >"$d/rel.audit"
"$bin/blade1" audit "$lib" "$test" >"$d/dev.audit"
cmp "$d/dev.audit" "$d/rel.audit"

# Literal positions and counters enter through CT wrappers. Exercise an
# ordinary caller separately: the same constants are not public there.
verify() {
    verify_both "$1" "$2"
    printf 'chacha20_%s_verify_exit=%d\n' "$3" "$1"
}

if [ "$trace_only" -eq 0 ]; then
    while IFS= read -r line; do
        case $line in
            *'(call vector-round state)'*) line='      (call quarter-round state 0 1 2 3)' ;;
        esac
        printf '%s\n' "$line"
    done <"$test" >"$d/mixed.blade"
    fresh_build "$d/mixed" "$bin/blade1" --mode=dev --nonfunc "$lib" "$d/mixed.blade"
    "$d/mixed"
    verify 8 "$d/mixed" mixed_rfc
    reject_release "$bin/blade_rel" "$d/rejected" --nonfunc "$lib" "$d/mixed.blade"
    for mode in dev release; do
        rm -f "$d/proof"
        case $mode in dev) cc=$bin/blade1 ;; release) cc=$bin/blade_rel ;; esac
        case $mode in dev) flag=--mode=dev ;; release) flag=build ;; esac
        "$cc" "$flag" --nonfunc "$lib" "$test" -o "$d/$mode"
        "$d/$mode"
        verify 0 "$d/$mode" "${mode}_rfc"
        printf '%s rfc8439_vectors=6 edge_lengths=130 tamper_bits=1136\n' "$mode"

        "$cc" "$flag" --nonfunc "$lib" "$entry" -o "$d/proof"
        verify 0 "$d/proof" "$mode"
        "$d/proof"
        printf '%s chacha20_ct_verifiers=2\n' "$mode"
    done
    "$bin/blade_rel" build --nonfunc "$lib" "$entry" -o "$d/audited"
    verify 0 "$d/audited" audited
    "$d/audited"
fi

# --ct-trace compares native trace mode's predicate and memory-index events,
# not elapsed times. Only the public length may change the trace.
"$bin/blade_rel" --mode=trace --nonfunc "$lib" "$test" -o "$d/trace"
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
