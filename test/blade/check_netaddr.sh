#!/bin/sh
case $0 in */*) . "${0%/*}/unit_common.sh" ;; *) . ./unit_common.sh ;; esac
lib=src/std/net/netaddr.blade
suite=test/blade/std_netaddr.blade
cc=$bin/blade_rel
./check.sh --built "$bin" "$lib" "$suite" >"$d/audit"
grep -Fxq 'trust NetAddr' "$d/audit"
expect_miss 'unexpected capability in NetAddr' grep -Eq '[(]axiom |[(]uses linux' "$lib" "$suite"

audits=0 controls=0
for mode in --mode=dev build --mode=release; do
    rm -f "$d/test"
    compiler=$cc
    if [ "$mode" = --mode=dev ]; then compiler=$bin/blade1; fi
    "$compiler" "$mode" --nonfunc --invariants "$lib" "$suite" -o "$d/test"
    # build publishes audited Release. Tuned Release is execution parity only.
    if [ "$mode" != --mode=release ]; then
        verify_both 0 "$d/test"
        audits=$((audits+2))
    fi
    "$d/test"
done

reject() {
    rc=0
    "$cc" build "$1" "$d/bad.blade" "$suite" -o "$d/rejected" 2>"$d/error" || rc=$?
    if [ "$rc" != "$2" ] || [ -e "$d/rejected" ]; then
        cat "$d/error" >&2
        echo "$fn $1: expected rejection $2 without publication, got $rc" >&2
        exit 1
    fi
    controls=$((controls+1))
}

# Each guard is necessary for a different RouteTable invariant.
for fn in routes-init route-put; do
    case $fn in
        routes-init) guard='      (assert (<= (len slots) 256))' ;;
        route-put) guard='              (assert (< i (len table.slots)))' ;;
    esac
    expect_output 1 grep -Fxc "$guard" "$lib"
    grep -Fvx "$guard" "$lib" >"$d/bad.blade"
    for flag in --invariants --nonfunc; do
        reject "$flag" 6
        grep -Fq "Unproved VC: struct invariant $fn:" "$d/error"
    done
done

# Reduce the actual LPM cost by one step, then understate its stack.
fn=route-lookup
lower_bound "$fn" steps <"$lib" >"$d/bad.blade"
reject --nonfunc 53
grep -Fxq "steps budget: $fn" "$d/error"
# Keep the deliberately tiny stack probe even if the LPM bound changes.
active=no changed=0
while IFS= read -r line; do
    case $line in
        "  (fn $fn "*) active=yes ;;
        '  (fn '*) active=no ;;
        '    (bounds (stack '*)
            if [ "$active" = yes ]; then
                line="    (bounds (stack 8)${line#*')'}"
                changed=$((changed+1))
            fi ;;
    esac
    printf '%s\n' "$line"
done <"$lib" >"$d/bad.blade"
[ "$changed" -eq 1 ]
reject --nonfunc 8
grep -Fq 'CFG peak requires' "$d/error"

cat >"$d/oversized.blade" <<'BLADE'
(module Oversized
  (export main)
  (import NetAddr)

  (fn main (params) u64
    (bounds (stack 10424) (steps 22))
    (spec
      (ensures (== result 0)))

    (body
      (var slots (array Route 257))
      (let table (routes-init slots))
      (return 0))))
BLADE
"$cc" build --nonfunc --invariants "$lib" "$d/oversized.blade" -o "$d/trap"
rc=0
"$d/trap" || rc=$?
[ "$rc" = 255 ]
controls=$((controls+1))

vectors=$(grep -c '^      (call vector ' "$suite") || exit $?
bad=$(grep -c '^      (call bad ' "$suite") || exit $?
[ "$vectors" -ge 37 ] && [ "$bad" -ge 60 ] || exit 1
printf 'netaddr_vectors=%d netaddr_malformed=%d netaddr_roundtrips=512 ' "$vectors" "$bad"
printf 'netaddr_containment=%d netaddr_lpm=162 ' "$((33*32 + 129*128))"
printf 'netaddr_audits=%d netaddr_controls=%d\n' "$audits" "$controls"
