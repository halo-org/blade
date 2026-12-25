#!/bin/sh
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
bin=${1:-build}
if [ ! -x "$bin/blade_rel" ]; then ./bootstrap.sh "$bin"; fi
d=$(mktemp -d "$bin/sort-u64.XXXXXXXX")
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
cc=$bin/blade_rel
lib=src/std/sort.blade
suite=test/blade/std_sort_u64.blade
./check.sh --built "$bin" "$lib" "$suite" >/dev/null

audits=0 controls=0
expect() {
    wanted=$1
    shift
    status=0
    "$@" || status=$?
    if [ "$status" -ne "$wanted" ]; then
        printf '%s: expected %d, got %d\n' "$*" "$wanted" "$status" >&2
        exit 1
    fi
    controls=$((controls+1))
}

for mode in --mode=dev build --mode=release; do
    compiler=$cc
    if [ "$mode" = --mode=dev ]; then compiler=$bin/blade1; fi
    "$compiler" "$mode" --nonfunc "$lib" "$suite" -o "$d/test"
    # Raw Release checks optimized execution outside the audited subset.
    if [ "$mode" != --mode=release ]; then
        "$bin/blade1" verify "$d/test"
        "$cc" verify "$d/test"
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
reject 10240 100000000 1025 6
grep -q '^Unproved VC: requires main:' "$d/err"
printf 'sort_u64_permutations=5040 sort_u64_audits=%d sort_u64_controls=%d\n' "$audits" "$controls"
