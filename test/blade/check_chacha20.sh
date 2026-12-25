#!/bin/sh
# Cold bootstrap by default. Reuse an existing fixed point with --built DIR.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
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
for file in "$lib" "$test"; do
    "$boot/blade_rel" fmt "$file" >"$d/fmt"
    cmp "$file" "$d/fmt"
done
"$boot/blade_rel" check "$lib" "$test"
"$boot/blade_rel" core "$lib" "$test"
"$boot/blade_rel" audit "$lib" "$test" >"$d/rel.audit"
"$boot/blade1" audit "$lib" "$test" >"$d/dev.audit"
cmp "$d/dev.audit" "$d/rel.audit"

# Report the native verifier separately. A matching event trace is not
# a certificate. Refusal (8) is informative; any other error is fatal.
audit() {
    rc=0
    "$boot/blade_rel" verify "$2" || rc=$?
    case $rc in 0|8) ;; *) exit "$rc";; esac
    printf "chacha20_%s_verify_exit=%d\n" "$1" "$rc"
}

if [ "$trace_only" -eq 0 ]; then
    for mode in dev release; do
        case $mode in dev) cc=$boot/blade1 ;; release) cc=$boot/blade_rel ;; esac
        "$cc" --mode="$mode" --nonfunc "$lib" "$test" -o "$d/$mode"
        "$d/$mode"
        audit "$mode" "$d/$mode"
        printf '%s rfc8439_vectors=6 edge_lengths=130 tamper_bits=1136\n' "$mode"
        # BLADETV1 has no public annotations. Prove the entire unmodified
        # module with real calls supplying public indices and counter.
        "$cc" --mode="$mode" --nonfunc "$lib" test/blade/ct_verify_chacha20.blade -o "$d/proof"
        "$boot/blade1" verify "$d/proof"
        "$boot/blade_rel" verify "$d/proof"
        "$d/proof"
        printf '%s chacha20_ct_verifiers=2\n' "$mode"
    done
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
    if [ "$n" -ne 0 ] && cmp -s "$d/ref.0" "$d/ref.$n"; then
        printf 'missing public-length trace variation at %d bytes\n' "$n" >&2
        exit 1
    fi
    compare_trace "$k2" "$left" 0
    if [ "$n" -gt 0 ]; then compare_trace "$k1" "$right" 0; fi
    compare_trace "$k2" "$right" 1
done
printf 'ct_trace_pairs=%d\n' "$comparisons"
