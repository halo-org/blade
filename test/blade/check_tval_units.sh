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
expose tval 'rewrite-ok tuned-register index-ordinary ordinary'
checks=0
for mode in dev release; do
    "$blade" --mode="$mode" "$d/fixture" -o "$d/image"
    "$blade" --mode="$mode" src/lex.blade src/parse.blade src/check.blade src/mir.blade \
        src/opt.blade src/x64.blade src/elf64.blade "$d/tval.blade" \
        test/blade/support.blade test/blade/tval_unit_controls.blade -o "$d/units"
    n=$("$d/units" <"$d/image") || fail "$mode TVal unit failed: $?"
    [ "$n" = 727 ] || fail "$mode: expected 727 TVal checks, got $n"
    checks=$((checks+n))
done
printf 'tval_unit_checks=%s\n' "$checks"
