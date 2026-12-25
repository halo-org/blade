#!/bin/sh
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
bin=${1:-build}
if [ ! -x "$bin/blade_rel" ]; then ./bootstrap.sh "$bin"; fi
d=$(mktemp -d)
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
lib=src/std/trace.blade
suite=test/blade/std_trace.blade
./check.sh --built "$bin" "$lib" "$suite" >/dev/null

for mode in --mode=dev build --mode=release; do
    cc=$bin/blade_rel
    if [ "$mode" = --mode=dev ]; then cc=$bin/blade1; fi
    "$cc" "$mode" --nonfunc --invariants "$lib" "$suite" -o "$d/test"
    # build is audited Release. The additional raw Release image exercises
    # the loop optimizer outside the verifier's instruction subset.
    if [ "$mode" != --mode=release ]; then
        "$bin/blade1" verify "$d/test"
        "$bin/blade_rel" verify "$d/test"
    fi
    "$d/test"
done

# Removing any of these guards must fail the corresponding struct VC
# under each independent entry point, before publication.
controls=0
for guard in '(>= (len buf) 64)' '(<= (len buf) 65535)' '(<= size 32)'     '(< head (len r.buf))' '(<= used (len r.buf))' '(<= first r.next)' '(<= r.first next)'; do
    while IFS= read -r line; do
        case $line in
            "      (assert $guard)") continue ;;
        esac
        printf '%s\n' "$line"
    done <"$lib" >"$d/unsafe.blade"
    for flag in --invariants --nonfunc; do
        status=0
        "$bin/blade_rel" build "$flag" "$d/unsafe.blade" "$suite" -o "$d/bad"             2>"$d/error" || status=$?
        [ "$status" -eq 6 ] && [ ! -e "$d/bad" ] || exit 1
        grep -q '^Unproved VC: struct invariant ' "$d/error"
        controls=$((controls + 1))
    done
done

for size in 63 65536; do
    cat >"$d/capacity.blade" <<BLADE
(module Capacity
  (export main)
  (import Trace)

  (fn main (params) u64
    (bounds (stack 65792) (heap 0) (steps 128))

    (body
      (var data (array u8 $size))
      (let ring (trace-init data true))
      (return 0))))
BLADE
    "$bin/blade_rel" build --nonfunc "$lib" "$d/capacity.blade" -o "$d/limit"
    status=0
    "$d/limit" || status=$?
    [ "$status" -eq 255 ]
    controls=$((controls + 1))
done
printf 'trace_positions=%d trace_bit_flips=512 trace_truncations=64 trace_controls=%d\n'     "$((67 * 33))" "$controls"
