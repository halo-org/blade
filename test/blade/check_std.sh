#!/bin/sh
# Cold bootstrap, compile the unmodified audited sources and run both native tiers.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; *) cd ../.. ;; esac
[ "${1:-}" = --built ] || ./bootstrap.sh build
d=$(mktemp -d build/std.XXXXXXXX)
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM

expect() (
    expected=$1 status=0
    shift
    "$@" || status=$?
    if [ "$status" -ne "$expected" ]; then
        printf 'Expected status %d, got %d: %s\n' "$expected" "$status" "$*" >&2
        exit 1
    fi
)

repeat() {
    left=$1
    while [ "$left" -gt 0 ]; do
        printf '%s' "$2"
        left=$((left - 1))
    done
}

set -- src/std/linux.blade src/std/ct.blade src/std/sha256.blade \
       src/std/slab.blade src/std/ring.blade src/std/sort.blade
for mode in dev release trace; do
    build/blade_rel --mode="$mode" "$@" test/blade/std_test.blade -o "$d/$mode"
    if [ "$mode" != trace ]; then
        "$d/$mode" "$d/$mode.file"
        printf blade-io | cmp - "$d/$mode.file"
        expect 42 "$d/$mode"
        printf '%s_native_bytes=%s\n' "$mode" "$(wc -c <"$d/$mode")"
    fi
done

# Compare symbolic index and predicate events, not wall times. Both inputs
# have the same public length but differ at every byte, including the first.
previous=
for n in 1 3 55 56 63 64 65 112 128; do
    "$d/trace" "$(repeat "$n" a)" test 2>"$d/left.$n"
    "$d/trace" "$(repeat "$n" '?')" test 2>"$d/right"
    cmp "$d/left.$n" "$d/right"
    bytes=$(wc -c <"$d/left.$n")
    [ "$bytes" -gt 0 ] && [ "$((bytes % 16))" -eq 0 ] || exit 1
    if [ -f "$previous" ] && cmp -s "$d/left.$n" "$previous"; then
        echo 'Trace failed to distinguish different public lengths' >&2
        exit 1
    fi
    previous=$d/left.$n
done

# A missing syscall axiom or an ill-typed variant must fail at compile time;
# valid operations with out-of-range operands must hit a runtime guard.
control() (
    stage=$1 expected=$2 expr=$3
    printf '%s\n' "(module Control (export main) (import Ring)
  (fn not32 (params (x u32)) u32 (uses) (bounds (stack 128) (heap 0) (steps 16))
    (body (return x)))
  (fn main (params) u64 (uses) (bounds (stack 2048) (heap 0) (steps 1024))
    (body (var r (array u64 66)) (call ring_init r) (return $expr))))" >"$d/control.blade"
    set -- build/blade_rel --mode=release src/std/ring.blade "$d/control.blade" -o "$d/control"
    if [ "$stage" = run ]; then
        "$@"
        expect "$expected" "$d/control"
    else
        expect "$expected" "$@" 2>"$d/diagnostic" || {
            while IFS= read -r line; do printf '%s\n' "$line" >&2; done <"$d/diagnostic"
            exit 1
        }
    fi
)
control compile 46 '(syscall1 3 0)'
control compile 36 '(payload (pop r) Empty)'
control compile 34 '(Value)'
control run 255 '(payload (pop r) Value)'
control run 255 '(be32 "abcd" 1)'
control run 255 '(ror32 1 32)'
# A declared helper takes precedence over the built-in with the same name.
control run 17 '(not32 17)'
printf 'native_std_modules=6 sha_vectors=4 slab_cycles=16 ring_states=4160 permutations=720 trace_pairs=9 negative_controls=6\n'
