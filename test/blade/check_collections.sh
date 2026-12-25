#!/bin/sh
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
bin=${1:-build}
if [ ! -x "$bin/blade_rel" ]; then ./bootstrap.sh "$bin"; fi
d=$(mktemp -d "$bin/collections.XXXXXXXX")
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
lib=src/std/collections.blade
suite=test/blade/std_collections.blade
./check.sh --built "$bin" "$lib" "$suite" >/dev/null

runs=0 audits=0
for mode in --mode=dev build --mode=release; do
    cc=$bin/blade_rel
    if [ "$mode" = --mode=dev ]; then cc=$bin/blade1; fi
    "$cc" "$mode" --nonfunc "$lib" "$suite" -o "$d/test"
    # build is audited Release. The extra raw Release run checks optimized
    # execution, which can use instructions outside the audit subset.
    if [ "$mode" != --mode=release ]; then
        "$bin/blade1" verify "$d/test"
        "$bin/blade_rel" verify "$d/test"
        audits=$((audits+2))
    fi
    "$d/test"
    runs=$((runs+1))
done

# A caller with enough steps for its own body, but not the bounded scan,
# must be rejected by --nonfunc before any ELF is published.
cat >"$d/short.blade" <<'BLADE'
(module Short
  (export main)
  (import Collections)

  (fn main (params) u64
    (bounds (stack 256) (heap 0) (steps 64))
    (spec
      (ensures (== result 0)))

    (body
      (var words (array u64 1))
      (assert (== (bit-count words) 0))
      (return 0))))
BLADE
"$bin/blade_rel" build "$lib" "$d/short.blade" -o "$d/control"
"$d/control"
status=0
"$bin/blade_rel" build --nonfunc "$lib" "$d/short.blade" -o "$d/short" 2>"$d/err" || status=$?
test "$status" -eq 53 && test ! -e "$d/short" || exit 1
grep -q '^steps budget: main$' "$d/err"
printf 'collection_runs=%d collection_audits=%d collection_controls=1\n' "$runs" "$audits"
