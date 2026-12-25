#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
blade=${1:-./build/blade_rel}
src=bench/blade
sed 's/(export digest benchmark)/(export digest benchmark initial K compress)/' "$src/sha256.blade" > "$tmp/sha.blade"
sed 's/(export benchmark sort_range)/(export benchmark sort_range split)/' "$src/quicksort.blade" > "$tmp/sort.blade"
run() {
    "$blade" "--mode=$1" "$tmp/sort.blade" "$tmp/sha.blade" test/blade/fast_ops.blade \
        "$src"/lib/*.blade -o "$tmp/check"
    "$tmp/check" > "$tmp/$2"
    test "$(wc -c < "$tmp/$2")" -eq 4096
}
run dev reference
run release native
cmp "$tmp/reference" "$tmp/native"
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
    "$blade" --mode=release "$tmp/sort.blade" "$tmp/sha.blade" "$tmp/trap.blade" \
        "$src"/lib/*.blade -o "$tmp/check"
    status=0
    "$tmp/check" || status=$?
    test "$status" -eq 255 || { echo "missed trap: $body" >&2; exit 1; }
done
sed 's/(pivot u64)/(pivot u32)/' "$tmp/sort.blade" > "$tmp/wrong.blade"
status=0
"$blade" --mode=release "$tmp/wrong.blade" "$src/native/quicksort.blade" \
    "$src"/lib/*.blade -o "$tmp/bad" 2>/dev/null || status=$?
test "$status" -eq 21 && test ! -f "$tmp/bad" || exit 1
sed -i '/(meta intrinsic split-lt-u64)/d' "$tmp/sort.blade"
sed -i 's/ct true intrinsic sha256-block/ct true/' "$tmp/sha.blade"
run release scalar
cmp "$tmp/reference" "$tmp/scalar"

echo '1290 sort ranges, SHA-256 abc plus 128 chained blocks, scalar and native agree; 11 negative controls'

# A caller's optional inline proofs must not change the cached library stream.
mkdir "$tmp/lib"
cp "$src"/lib/*.blade "$tmp/lib/"
for name in quicksort sha256; do
    cp "$src/$name.blade" "$tmp/$name.blade"
    cp "$src/native/$name.blade" "$tmp/driver.blade"
    for pass in 1 2; do
        "$blade" --mode=release --cache "$tmp/$name.blade" "$tmp/driver.blade" \
            "$tmp"/lib/*.blade -o "$tmp/pass$pass" 2> "$tmp/log" || { cat "$tmp/log" >&2; exit 1; }
    done
    cmp "$tmp/pass1" "$tmp/pass2"
done
