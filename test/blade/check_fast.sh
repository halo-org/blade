#!/bin/sh
set -eu
case $0 in */*) . "${0%/*}/check_common.sh" ;; *) . ./check_common.sh ;; esac
check_root
check_workspace
tmp=$d
checks=0
controls=0
blade=${1:-./build/blade_rel}
src=bench/blade

# An all-maximum leaf must not discard the deferred lower half. Check
# each key at its rank, breaking ties by original position, in both tiers.
for mode in build --mode=release; do
    fresh_build "$tmp/ranges" "$blade" "$mode" "$src/quicksort.blade" \
        "$src/lib/random64.blade" "$src/lib/fold.blade" test/blade/quicksort_ranges.blade
    "$tmp/ranges"
done
checks=$((checks + 3*65))

# Check every byte against independent scalar predicates in all profiles.
for mode in --mode=dev --mode=release build --mode=trace; do
    fresh_build "$tmp/sets" "$blade" "$mode" test/blade/byte_sets.blade
    "$tmp/sets"
done
checks=$((checks + 13*256))

# Refuse to run a control against unmodified source if a fixture changes.
replace() {
    matches=0
    while IFS= read -r line; do
        case $line in
            *"$2"*)
                matches=$((matches+1))
                line=${line%%"$2"*}$3${line#*"$2"} ;;
        esac
        printf '%s\n' "$line"
    done <"$1"
    [ "$matches" -eq 1 ] || { echo "expected one $2 in $1" >&2; exit 1; }
}
replace "$src/sha256.blade" '(export digest benchmark)' '(export digest benchmark initial K compress)' >"$tmp/sha.blade"
replace "$src/quicksort.blade" '(export benchmark sort_range)' '(export benchmark sort_range split)' >"$tmp/sort.blade"
run() {
    rm -f "$tmp/check"
    "$blade" "--mode=$1" "$tmp/sort.blade" "$tmp/sha.blade" test/blade/fast_ops.blade \
        "$src"/lib/*.blade -o "$tmp/check"
    "$tmp/check" > "$tmp/$2"
    expect_output 4096 wc -c <"$tmp/$2"
    # Each successful run checks 5 x 258 sort ranges, the abc digest
    # and the size of its trace. Count block equivalence after cmp.
    checks=$((checks + 5*258 + 1 + 1))
}
run dev reference
run release native
cmp "$tmp/reference" "$tmp/native"
checks=$((checks+128))
for body in \
    '(let x (ror32 1 (u32 (- (argc) 1))))' '(let x (ror32 1 (u32 (+ (argc) 31))))' '(let x (be32 b (u32 (+ (argc) 60))))' \
    '(for i 0 (+ (argc) 8) (body (put s i 1)))' \
    '(for i 0 8 (body (let i (+ (argc) 7)) (put s i 1)))' \
    '(for i 0 8 (body (set! i (+ (argc) 7)) (put s i 1)))' \
    '(call compress (window s 0 (+ (argc) 6)) b K)' '(call compress s (window b 0 (+ (argc) 62)) K)' \
    '(call compress s b (window K 0 (+ (argc) 62)))' '(let x (split a 0 (u32 (+ (argc) 16)) 1))'; do
    cat >"$tmp/trap.blade" <<BLADE
(module Trap (export main) (import QuickSort Sha256 ror32 be32)
  (fn main (params) u64 (uses linux) (bounds (stack 8192) (heap 0) (steps 200000))
    (body (var s (array u32 8)) (var b (array u8 64)) (var a (array u64 16))
          $body (return 0))))
BLADE
    rm -f "$tmp/check"
    "$blade" --mode=release "$tmp/sort.blade" "$tmp/sha.blade" "$tmp/trap.blade" \
        "$src"/lib/*.blade -o "$tmp/check"
    status=0
    "$tmp/check" || status=$?
    test "$status" -eq 255 || { echo "missed trap: $body" >&2; exit 1; }
    controls=$((controls+1))
done
replace "$tmp/sort.blade" '(pivot u64)' '(pivot u32)' >"$tmp/wrong.blade"
status=0
"$blade" --mode=release "$tmp/wrong.blade" "$src/native/quicksort.blade" \
    "$src"/lib/*.blade -o "$tmp/bad" 2>/dev/null || status=$?
test "$status" -eq 21 && test ! -f "$tmp/bad" || exit 1
controls=$((controls+1))
replace "$tmp/sort.blade" '(meta intrinsic split-lt-u64)' '' >"$tmp/plain-sort"
replace "$tmp/sha.blade" 'ct true intrinsic sha256-block' 'ct true' >"$tmp/plain-sha"
cp "$tmp/plain-sort" "$tmp/sort.blade"
cp "$tmp/plain-sha" "$tmp/sha.blade"
cmp "$tmp/plain-sort" "$tmp/sort.blade"
cmp "$tmp/plain-sha" "$tmp/sha.blade"
run release scalar
cmp "$tmp/reference" "$tmp/scalar"
checks=$((checks+128))

# A caller's optional inline proofs must not change the cached library stream.
mkdir "$tmp/lib"
cp "$src"/lib/*.blade "$tmp/lib/"
for name in quicksort sha256; do
    cp "$src/$name.blade" "$tmp/$name.blade"
    rm -f "$tmp/driver.blade"
    cp "$src/native/$name.blade" "$tmp/driver.blade"
    rm -f "$tmp/pass1" "$tmp/pass2"
    for pass in 1 2; do
        "$blade" --mode=release --cache "$tmp/$name.blade" "$tmp/driver.blade" \
            "$tmp"/lib/*.blade -o "$tmp/pass$pass" 2> "$tmp/log" || { cat "$tmp/log" >&2; exit 1; }
    done
    grep -Fxq "cache hit: $tmp/$name.blade" "$tmp/log"
    cmp "$tmp/pass1" "$tmp/pass2"
    checks=$((checks+2))
done
printf 'fast_checks=%d fast_controls=%d\n' "$checks" "$controls"
