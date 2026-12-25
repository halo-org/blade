#!/bin/sh
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
bin=${1:-build}
if [ ! -x "$bin/blade_rel" ]; then ./bootstrap.sh "$bin"; fi
d=$(mktemp -d "$bin/mux.XXXXXXXX")
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
lib=src/std/mux.blade
suite=test/blade/std_mux.blade
cc=$bin/blade_rel
./check.sh --built "$bin" "$lib" "$suite" >/dev/null
"$cc" audit "$lib" >"$d/view"
grep -Fxq 'trust Mux' "$d/view"
if grep -Eq 'linux|[(]axiom |[(]trust ' "$lib" "$d/view"; then exit 1; fi
grep -Fq '(inv (<= self.tx 64) (<= self.rx 64))' "$d/view"
grep -Fq '(inv (<= self.buffered 66))' "$d/view"

audits=0 controls=0
for mode in --mode=dev build --mode=trace --mode=release; do
    compiler=$cc
    if [ "$mode" = --mode=dev ]; then compiler=$bin/blade1; fi
    "$compiler" "$mode" --invariants --nonfunc "$lib" "$suite" -o "$d/run"
    # build produces audited Release. Tuned Release is an execution-only
    # cross-check outside the machine verifier's instruction subset.
    if [ "$mode" != --mode=release ]; then
        "$bin/blade1" verify "$d/run"
        "$cc" verify "$d/run"
        audits=$((audits + 2))
    fi
    "$d/run" 2>/dev/null
done

reject() {
    expected=$1 status=0
    shift
    "$cc" build "$@" "$d/bad.blade" "$suite" -o "$d/bad" 2>"$d/error" || status=$?
    if [ "$status" -ne "$expected" ] || [ -e "$d/bad" ]; then
        cat "$d/error" >&2
        echo "$fn: expected exit $expected without publication, got $status" >&2
        exit 1
    fi
    controls=$((controls + 1))
}

# Remove the snapshot and cursor guards, or force an over-limit write
# to one direction. Both strict flags must reject all five mutants.
for field in tx rx buffered send receive; do
    case $field in
        tx|rx) fn=mux-stream ;;
        buffered) fn=mux-step ;;
        send|receive) fn=advance ;;
    esac
    while IFS= read -r line; do
        case $field:$line in
            tx:*'(assert (<= tx 64))'|rx:*'(assert (<= rx 64))'|buffered:*'(assert (<= n 66))') continue ;;
            send:*'(set! s.tx next))') line='          (set! s.tx 65))' ;;
            receive:*'(set! s.rx next)))') line='          (set! s.rx 65)))' ;;
        esac
        printf '%s\n' "$line"
    done <"$lib" >"$d/bad.blade"
    for flag in --invariants --nonfunc; do
        reject 6 "$flag"
        grep -Fq "Unproved VC: struct invariant $fn:" "$d/error"
    done
done

# A one-unit cut to any library bound must also fail strict build.
for fn in mux-init mux-stream advance apply-frame mux-send mux-step; do
    for cost in steps stack; do
        active=no
        while IFS= read -r line; do
            case $line in
                "  (fn $fn"|"  (fn $fn "*) active=yes ;;
                '    (bounds '*)
                    if [ "$active" = yes ]; then
                        tail=${line#*"($cost "}
                        value=${tail%%")"*}
                        line=${line%"$tail"}$((value - 1))${tail#"$value"}
                        active=no
                    fi ;;
            esac
            printf '%s\n' "$line"
        done <"$lib" >"$d/bad.blade"
        if [ "$cost" = steps ]; then
            reject 53 --nonfunc
            grep -Fxq "steps budget: $fn" "$d/error"
        else
            reject 8 --nonfunc
        fi
    done
done
printf 'mux_splits=2272 mux_transfers=4096 mux_bad_frames=18 mux_audits=%d mux_controls=%d\n' \
    "$audits" "$controls"
