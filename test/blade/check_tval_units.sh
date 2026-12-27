#!/bin/sh
# Exercise audit-native and literal rewrites in both modes. Invalid inputs
# exist only as in-memory test data and are never written or executed.
case $0 in
    */*) . "${0%/*}/unit_common.sh" ;;
    *) . ./unit_common.sh ;;
esac
cat >"$d/fixture" <<'BLADE'
(module Pair
  (export main)
  (import)

  (fn leaf (params) u64
    (bounds (stack 16) (steps 8))

    (body
      (return 1)))

  (fn main (params) u64
    (bounds (stack 32) (steps 32))

    (body
      (return (leaf)))))
BLADE
expose tval 'rewrite-ok tuned-register index-ordinary ordinary feature-probe partition-prefix prefix-search guarded-vector ct-vector-op ct-sha'
checks=0
for mode in dev release; do
    "$blade" --mode="$mode" "$d/fixture" -o "$d/image"
    "$blade" --mode="$mode" src/lex.blade src/parse.blade src/check.blade src/mir.blade \
        src/opt.blade src/x64.blade src/elf64.blade "$d/tval.blade" \
        test/blade/support.blade test/blade/tval_unit_controls.blade -o "$d/units"
    n=$("$d/units" <"$d/image") || fail "$mode TVal unit failed: $?"
    [ "$n" = 727 ] || fail "$mode: expected 727 TVal checks, got $n"
    checks=$((checks+n))
    # Truncate every emitted region byte by byte. For SHA-NI, test the
    # XMM transfer rules directly and perturb the guards and return.
    for name in quicksort btree_ops byte_scan simd_dot sha256; do
        case $name in
            quicksort) expected=924 ;;
            btree_ops) expected=305 ;;
            byte_scan) expected=723 ;;
            simd_dot) expected=763 ;;
            sha256) expected=1374 ;;
        esac
        "$blade" --mode=release "bench/blade/$name.blade" "bench/blade/native/$name.blade" \
            bench/blade/lib/*.blade -o "$d/$name"
        n=$("$d/units" "$name" <"$d/$name") || fail "$mode $name TVal unit failed: $?"
        [ "$n" = "$expected" ] || fail "$mode $name: expected $expected TVal checks, got $n"
        checks=$((checks+n))
    done
done
printf 'tval_unit_checks=%s\n' "$checks"
