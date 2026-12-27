#!/bin/sh
case $0 in */*) . "${0%/*}/unit_common.sh" ;; *) . ./unit_common.sh ;; esac
lib=src/std/collections/bytering.blade
suite=test/blade/std_bytering.blade
cc=$bin/blade_rel
./check.sh --built "$bin" "$lib" "$suite" >/dev/null
property=test/property/bytering.blade
./check.sh --built "$bin" "$lib" src/std/encoding/io.blade src/std/testing/*.blade "$property" >/dev/null
change '(ring-pop-byte (ref ring))' '(double-pop (ref ring))' <"$property" >"$d/double.blade"

# The status report covers scalar return bounds. Preservation of the
# three struct clauses is checked separately by both flags below.
"$cc" audit --status "$lib" >"$d/status"
proved=$(grep -c '^  ensures \[proved\]' "$d/status") || exit $?
[ "$proved" -ge 7 ]

. test/blade/opaque.sh
open_record ByteRing ByteRingState <"$lib" >"$d/open.blade"
private_record "$cc" "$lib" "$d/open.blade" ByteRings ByteRing \
    '(var buf (array u8 8)) (var obj ByteRing (ring-init buf))' head '(ByteRing buf 0 0)'
audits=0 controls=5
printf 'error[E-PROPERTY]: byte-ring --replay 1 expected=49 actual=256 initial=empty,capacity:2 trace: write 2 pop\n' >"$d/expected"
for mode in --mode=dev build --mode=trace --mode=release; do
    rm -f "$d/test"
    compiler=$cc
    if [ "$mode" = --mode=dev ]; then compiler=$bin/blade1; fi
    "$compiler" "$mode" --invariants --nonfunc "$lib" "$suite" -o "$d/test"
    fresh_build "$d/plain" "$compiler" "$mode" --invariants --nonfunc "$d/open.blade" "$suite"
    cmp "$d/test" "$d/plain"
    fresh_build "$d/property" "$compiler" "$mode" --invariants --nonfunc --std "$property"
    fresh_build "$d/double" "$compiler" "$mode" --invariants --nonfunc --std "$d/double.blade"
    # build is audited Release. The extra tuned Release run checks execution
    # parity outside the machine verifier's supported instruction subset.
    if [ "$mode" != --mode=release ]; then
        verify_both 0 "$d/test"
        verify_both 0 "$d/property"
        verify_both 0 "$d/double"
        audits=$((audits + 6))
    fi
    "$d/test" 2>/dev/null

    # A second pop must fail after shrinking, but neither operation alone
    # can expose the extra removal. Pin the same witness across all modes.
    "$d/property" >"$d/trace"
    [ ! -s "$d/trace" ]
    status 1 "$d/double" >"$d/trace"
    if ! cmp "$d/expected" "$d/trace"; then
        cat "$d/trace" >&2
        fail "byte ring property ($mode)"
    fi
    if [ "$mode" = build ]; then status 255 "$d/double" >/dev/full; fi
done
controls=$((controls + 2))

# Change both the layout and the algorithm. The two positions wrap at
# twice the capacity to distinguish empty from full. Reuse the exact same
# clients (including their contracts and cost bounds) and shrunk witness.
"$cc" check --manifest test/property/bytering_variants.blade --all-rows
cursors=test/property/bytering_cursors.blade
./check.sh --built "$bin" "$cursors" "$suite" >/dev/null
"$cc" audit --status "$cursors" >"$d/status"
alternate=$(grep -c '^  ensures \[proved\]' "$d/status") || exit $?
[ "$alternate" -ge 7 ]
fresh_build "$d/states" "$cc" build --invariants --nonfunc "$cursors" "$suite"
fresh_build "$d/replay" "$cc" build --invariants --nonfunc --std "$cursors" "$property"
fresh_build "$d/replay-bad" "$cc" build --invariants --nonfunc --std "$cursors" "$d/double.blade"
verify_both 0 "$d/states"
verify_both 0 "$d/replay"
verify_both 0 "$d/replay-bad"
"$d/states"
"$d/replay" >"$d/trace"
[ ! -s "$d/trace" ]
status 1 "$d/replay-bad" >"$d/trace"
cmp "$d/expected" "$d/trace"
audits=$((audits + 6))

# Delete one guard at a time from the actual constructor, reservation or
# advance. An unchecked field update must fail before ELF publication.
for guard in 1 2 3 4 5; do
    i=0 fn= target=
    while IFS= read -r line; do
        case $line in
            '  (fn '*) name=${line#*fn }; fn=${name%% *} ;;
            '      (assert '*)
                i=$((i + 1))
                if [ "$i" -eq "$guard" ]; then target=$fn; continue; fi ;;
        esac
        printf '%s\n' "$line"
    done <"$lib" >"$d/unsafe.blade"
    [ -n "$target" ]
    for flag in --invariants --nonfunc; do
        status=0
        "$cc" build "$flag" "$d/unsafe.blade" "$suite" -o "$d/bad" 2>"$d/error" || status=$?
        [ "$status" -eq 6 ] && [ ! -e "$d/bad" ] || exit 1
        grep -Fq "Unproved VC: struct invariant $target:" "$d/error"
        controls=$((controls + 1))
    done
done

for capacity in 0 65536; do
    cat >"$d/invalid.blade" <<BLADE
(module Invalid
  (export main)
  (import ByteRings)

  (fn main (params) u64
    (bounds (stack 65792) (steps 128))
    (spec
      (ensures (== result 0)))

    (body
      (var buf (array u8 65536))
      (let r (ring-init (window buf 0 $capacity)))
      (return 0))))
BLADE
    rm -f "$d/trap"
    "$cc" build --nonfunc "$lib" "$d/invalid.blade" -o "$d/trap"
    status=0
    "$d/trap" || status=$?
    [ "$status" -eq 255 ]
    controls=$((controls + 1))
done
printf 'bytering_states=1632 bytering_audits=%d bytering_controls=%d bytering_proved_posts=%d\n' \
    "$audits" "$controls" "$proved"
