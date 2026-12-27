#!/bin/sh
case $0 in */*) . "${0%/*}/unit_common.sh" ;; *) . ./unit_common.sh ;; esac
cc=$bin/blade_rel
lib=src/std/sort.blade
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

set -- test/property/property.blade test/property/sort.blade
./check.sh --built "$bin" "$lib" "$@" >/dev/null
fresh_build "$d/property" "$cc" build --invariants --nonfunc "$lib" "$@"
"$d/property"

# Narrow only the final equality. The lower bound still holds, but an
# absent key can now match a different value with the same low word.
match='(== (at a lo) key)'
narrow='(== (u32 (at a lo)) (u32 key))'
changes=0
while IFS= read -r line; do
    case $line in
        *"$match"*)
            line="${line%%"$match"*}$narrow${line#*"$match"}"
            changes=$((changes+1)) ;;
    esac
    printf '%s\n' "$line"
done <"$lib" >"$d/narrow.blade"
[ "$changes" = 1 ] || fail 'expected one equality in search'
fresh_build "$d/narrow" "$cc" build "$d/narrow.blade" "$@"
expect 1 "$d/narrow" >"$d/witness"
# The singleton 0xe000000000000000 must not match 0x100000000.
printf 'sort high nibbles: e\n' >"$d/expected"
cmp "$d/expected" "$d/witness"
expect 255 "$d/narrow" >/dev/full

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
