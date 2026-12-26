#!/bin/sh
set -eu
case $0 in */*) . "${0%/*}/unit_common.sh" ;; *) . ./unit_common.sh ;; esac
lib=src/std/trace.blade
suite=test/blade/std_trace.blade
./check.sh --built "$bin" "$lib" "$suite" >/dev/null

for mode in --mode=dev build --mode=release; do
    cc=$bin/blade_rel
    if [ "$mode" = --mode=dev ]; then cc=$bin/blade1; fi
    rm -f "$d/test"
    "$cc" "$mode" --nonfunc --invariants "$lib" "$suite" -o "$d/test"
    # build is audited Release. The additional raw Release image exercises
    # the loop optimizer outside the verifier's instruction subset.
    if [ "$mode" != --mode=release ]; then
        verify_both 0 "$d/test"
    fi
    "$d/test"
done

# Removing any of these guards must fail the corresponding struct VC
# under each independent entry point, before publication.
controls=0
for guard in '(>= (len buf) 64)' '(<= (len buf) 65535)' '(<= size 32)' \
    '(< head (len r.buf))' '(<= used (len r.buf))' '(<= first r.next)' '(<= r.first next)'; do
    changed=0
    while IFS= read -r line; do
        case $line in
            "      (assert $guard)") changed=$((changed+1)); continue ;;
        esac
        printf '%s\n' "$line"
    done <"$lib" >"$d/unsafe.blade"
    [ "$changed" = 1 ] || fail "expected one guard: $guard"
    for flag in --invariants --nonfunc; do
        status 6 "$blade" build "$flag" "$d/unsafe.blade" "$suite" -o "$d/bad" 2>"$d/error"
        [ ! -e "$d/bad" ]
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
    rm -f "$d/limit"
    "$blade" build --nonfunc "$lib" "$d/capacity.blade" -o "$d/limit"
    status 255 "$d/limit"
    controls=$((controls + 1))
done
printf 'trace_positions=%d trace_bit_flips=512 trace_truncations=64 trace_controls=%d\n' \
    "$((67 * 33))" "$controls"
