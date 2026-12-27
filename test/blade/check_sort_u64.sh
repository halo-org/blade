#!/bin/sh
case $0 in */*) . "${0%/*}/unit_common.sh" ;; *) . ./unit_common.sh ;; esac
cc=$bin/blade_rel
lib=src/std/collections/sort.blade
suite=test/blade/std_sort_u64.blade
./check.sh --built "$bin" "$lib" "$suite" >/dev/null

audits=0 controls=0
expect() {
    status "$@"
    controls=$((controls+1))
}

for mode in --mode=dev build --mode=release; do
    rm -f "$d/test"
    compiler=$cc
    if [ "$mode" = --mode=dev ]; then compiler=$bin/blade1; fi
    "$compiler" "$mode" --nonfunc "$lib" "$suite" -o "$d/test"
    # Raw Release checks optimized execution outside the audited subset.
    if [ "$mode" != --mode=release ]; then
        verify_both 0 "$d/test"
        audits=$((audits+2))
    fi
    "$d/test"
    expect 255 "$d/test" oversize
    expect 255 "$d/test" oversize search
done

# Replay the source invariants. Invalid inputs must fail the precondition
# itself, not just trap later in the implementation.
"$cc" --mode=release src/lex.blade src/parse.blade src/fmt.blade test/blade/support.blade \
    test/blade/contract_source.blade test/blade/library_monitor.blade -o "$d/monitor"
"$d/monitor" "$lib" >"$d/guarded.blade"
"$cc" --mode=dev test/blade/library_reference.blade test/blade/library_predicates.blade \
    "$d/guarded.blade" "$suite" -o "$d/replay"
"$d/replay"
expect 89 "$d/replay" oversize
expect 89 "$d/replay" oversize search
expect 89 "$d/replay" unsorted high word
expect 89 "$d/replay" unsorted last high word

set -- src/std/testing/*.blade src/std/encoding/io.blade test/property/sort.blade
./check.sh --built "$bin" "$lib" "$@" >/dev/null
fresh_build "$d/property" "$cc" build --invariants --nonfunc "$lib" "$@"
"$d/property"

# Narrow only the final equality. The lower bound still holds, but an
# absent key can now match a different value with the same low word.
match='(== (at a lo) key)'
narrow='(== (u32 (at a lo)) (u32 key))'
change "$match" "$narrow" <"$lib" >"$d/narrow.blade"
fresh_build "$d/narrow" "$cc" build "$d/narrow.blade" "$@"
expect 1 "$d/narrow" >"$d/witness"
# The singleton 0x1000000000000000 must not match 0x100000000.
printf 'error[E-PROPERTY]: sort --replay 1 expected=1 actual=0 initial=n:64 high-nibbles=1\n' >"$d/expected"
cmp "$d/expected" "$d/witness"
expect 255 "$d/narrow" >/dev/full

# Replay all four instantiated length contracts at capacity, then move
# each width past its limit. Keep the two search results observable.
cat >"$d/full.blade" <<'BLADE'
(module Witness
  (export main)
  (import Sort)

  (fn main (params) u64
    (bounds (stack 16384) (steps 300000000))
    (spec (ensures (== result 0)))

    (body
      (var small (array u32 1024))
      (var large (array u64 1024))
      (call quicksort small)
      (call quicksort-u64 large)
      (let first (binary_search small 1))
      (let second (binary-search-u64 large 1))
      (assert (== first 1024))
      (assert (== second 1024))
      (return 0))))
BLADE
"$cc" audit --status "$lib" "$d/full.blade" >"$d/audit"
[ "$(grep -Fxc '  requires [proved] (<= (len a) 1024)' "$d/audit")" = 4 ]
fresh_build "$d/full" "$cc" build --nonfunc "$lib" "$d/full.blade"
"$d/full"
for type in u32 u64; do
    change "(array $type 1024)" "(array $type 1025)" <"$d/full.blade" >"$d/oversize.blade"
    expect 6 "$cc" build --nonfunc "$lib" "$d/oversize.blade" -o "$d/oversize" 2>"$d/err"
    grep -q '^Unproved VC: requires main:' "$d/err"
    no_output "$d/oversize"
done

# Check both resource limits across the call, plus a statically known
# oversize slice. None of these failures may publish the executable.
reject() {
    cat >"$d/bad.blade" <<BLADE
(module Short
  (export main)
  (import Sort)

  (fn main (params) u64
    (bounds (stack $1) (heap 0) (steps $2))

    (body
      (var a (array u64 $3))
      (call quicksort-u64 a)
      (return 0))))
BLADE
    status=0
    "$cc" build --nonfunc "$lib" "$d/bad.blade" -o "$d/bad" 2>"$d/err" || status=$?
    if [ "$status" -ne "$4" ]; then cat "$d/err" >&2; exit 1; fi
    controls=$((controls+1))
    [ ! -e "$d/bad" ]
}
reject 1024 64 1 53
grep -q '^steps budget: main$' "$d/err"
reject 32 100000000 1 8
grep -Fq 'CFG peak requires' "$d/err"
reject 10240 100000000 1025 6
grep -q '^Unproved VC: requires main:' "$d/err"
printf 'sort_u64_permutations=5040 sort_u64_audits=%d sort_u64_controls=%d\n' "$audits" "$controls"
