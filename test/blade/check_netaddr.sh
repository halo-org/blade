#!/bin/sh
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
bin=${1:-build}
if [ ! -x "$bin/blade_rel" ]; then ./bootstrap.sh "$bin"; fi
d=$(mktemp -d "$bin/netaddr.XXXXXXXX")
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
lib=src/std/netaddr.blade
suite=test/blade/std_netaddr.blade
cc=$bin/blade_rel
./check.sh --built "$bin" "$lib" "$suite" >"$d/audit"
grep -Fxq 'trust NetAddr' "$d/audit"
if grep -Eq '[(]axiom |[(]uses linux' "$lib" "$suite"; then exit 1; fi

audits=0 controls=0
for mode in --mode=dev build --mode=release; do
    compiler=$cc
    if [ "$mode" = --mode=dev ]; then compiler=$bin/blade1; fi
    "$compiler" "$mode" --nonfunc --invariants "$lib" "$suite" -o "$d/test"
    # build publishes audited Release. Tuned Release is execution parity only.
    if [ "$mode" != --mode=release ]; then
        "$bin/blade1" verify "$d/test"
        "$cc" verify "$d/test"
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
    grep -Fvx "$guard" "$lib" >"$d/bad.blade"
    for flag in --invariants --nonfunc; do
        reject "$flag" 6
        grep -Fq "Unproved VC: struct invariant $fn:" "$d/error"
    done
done

# Reduce the actual LPM cost by one step, then understate its stack.
fn=route-lookup
for cost in steps stack; do
    active=0
    while IFS= read -r line; do
        case $line in
            "  (fn $fn "*) active=1 ;;
            '    (bounds (stack '*)
                if [ "$active" = 1 ]; then
                    count=${line##*steps }
                    count=${count%??}
                    case $cost in
                        steps) line="${line% (steps*} (steps $((count-1))))" ;;
                        stack) line="    (bounds (stack 8) (steps $count))" ;;
                    esac
                    active=0
                fi ;;
        esac
        printf '%s\n' "$line"
    done <"$lib" >"$d/bad.blade"
    case $cost in
        steps) reject --nonfunc 53; grep -Fxq "steps budget: $fn" "$d/error" ;;
        stack) reject --nonfunc 8 ;;
    esac
done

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

vectors=$(grep -c '^      (call vector ' "$suite")
bad=$(grep -c '^      (call bad ' "$suite")
[ "$vectors" -ge 37 ] && [ "$bad" -ge 60 ] || exit 1
printf 'netaddr_vectors=%d netaddr_malformed=%d netaddr_roundtrips=512 ' "$vectors" "$bad"
printf 'netaddr_containment=%d netaddr_lpm=162 ' "$((33*32 + 129*128))"
printf 'netaddr_audits=%d netaddr_controls=%d\n' "$audits" "$controls"
