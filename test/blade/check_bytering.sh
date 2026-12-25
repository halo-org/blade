#!/bin/sh
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
bin=${1:-build}
if [ ! -x "$bin/blade_rel" ]; then ./bootstrap.sh "$bin"; fi
d=$(mktemp -d "$bin/bytering.XXXXXXXX")
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
lib=src/std/bytering.blade
suite=test/blade/std_bytering.blade
cc=$bin/blade_rel
./check.sh --built "$bin" "$lib" "$suite" >/dev/null

# The status report covers scalar return bounds. Preservation of the
# three struct clauses is checked separately by both flags below.
"$cc" audit --status "$lib" >"$d/status"
proved=$(grep -c '^  ensures \[proved\]' "$d/status")
[ "$proved" -ge 7 ]

audits=0 controls=0
for mode in --mode=dev build --mode=trace --mode=release; do
    compiler=$cc
    if [ "$mode" = --mode=dev ]; then compiler=$bin/blade1; fi
    "$compiler" "$mode" --invariants --nonfunc "$lib" "$suite" -o "$d/test"
    # build is audited Release. The extra tuned Release run checks execution
    # parity outside the machine verifier's supported instruction subset.
    if [ "$mode" != --mode=release ]; then
        "$bin/blade1" verify "$d/test"
        "$bin/blade_rel" verify "$d/test"
        audits=$((audits + 2))
    fi
    "$d/test" 2>/dev/null
done

# Delete one guard at a time from the actual constructor, reservation or
# advance. An unchecked field update must fail before ELF publication.
for guard in 1 2 3 4 5; do
    i=0 fn=
    while IFS= read -r line; do
        case $line in
            '  (fn '*) name=${line#*fn }; fn=${name%% *} ;;
            '      (assert '*)
                i=$((i + 1))
                if [ "$i" -eq "$guard" ]; then target=$fn; continue; fi ;;
        esac
        printf '%s\n' "$line"
    done <"$lib" >"$d/unsafe.blade"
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
    "$cc" build --nonfunc "$lib" "$d/invalid.blade" -o "$d/trap"
    status=0
    "$d/trap" || status=$?
    [ "$status" -eq 255 ]
    controls=$((controls + 1))
done
printf 'bytering_states=1632 bytering_audits=%d bytering_controls=%d bytering_proved_posts=%d\n' \
    "$audits" "$controls" "$proved"
