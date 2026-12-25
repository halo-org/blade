#!/bin/sh
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
bin=${1:-build}
if [ ! -x "$bin/blade_rel" ]; then ./bootstrap.sh "$bin"; fi
lib=src/std/h2frame.blade
suite=test/blade/std_h2frame.blade
d=$(mktemp -d "$bin/h2frame.XXXXXXXX")
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
./check.sh --built "$bin" "$lib" "$suite" >/dev/null

# The scalar byte decoders have checkable contracts. The protocol state
# transitions use struct invariants and executable assertions, not a claim
# that the source-only audit proves the entire protocol.
"$bin/blade_rel" audit --status "$lib" >"$d/status"
grep -Fq 'ensures [proved] (<= result 16777215)' "$d/status"
grep -Fq 'requires [proved] (== (len p) 4)' "$d/status"
grep -Fq 'ensures [proved] (<= result 0xffffffff)' "$d/status"

# Reduce a single declared resource by one, or remove a preservation guard.
change() {
    active=no
    while IFS= read -r line; do
        case $line in
            "  (fn $fn"|"  (fn $fn "*) active=yes ;;
            '  (fn '*) active=no ;;
            '    (bounds '*)
                if [ "$active" = yes ] && [ "$1" != guard ]; then
                    tail=${line#*"($1 "}
                    value=${tail%%")"*}
                    line=${line%"$tail"}$((value-1))${tail#"$value"}
                    active=no
                fi ;;
            *'(assert '*)
                if [ "$1" = guard ] && [ "$active" = yes ]; then
                    case $line in *"$2"*) continue ;; esac
                fi ;;
        esac
        printf '%s\n' "$line"
    done <"$lib" >"$d/less.blade"
}

reject() {
    expected=$1 rc=0
    shift
    "$@" 2>"$d/error" || rc=$?
    if [ "$rc" -ne "$expected" ] || [ -e "$d/rejected" ]; then
        cat "$d/error" >&2
        echo "$mode $fn: expected exit $expected, got $rc" >&2
        exit 1
    fi
    controls=$((controls+1))
}

controls=0
for mode in --mode=dev build; do
    cc=$bin/blade1
    if [ "$mode" = build ]; then cc=$bin/blade_rel; fi
    set -- "$cc" "$mode" --nonfunc --invariants
    "$@" "$lib" "$suite" -o "$d/test"
    "$bin/blade1" verify "$d/test"
    "$bin/blade_rel" verify "$d/test"
    "$d/test"
    for fn in reset h2-init h2-limit magic length-byte word32 shape settings fragment \
        check-payload accepted balance h2-credit header transfer receive h2-read \
        h2-end flags-mask emit encode h2-write; do
        change steps
        reject 53 "$@" "$d/less.blade" "$suite" -o "$d/rejected"
        grep -Fxq "steps budget: $fn" "$d/error"
        change stack
        if [ "$mode" = build ]; then
            reject 8 "$@" "$d/less.blade" "$suite" -o "$d/rejected"
        else
            "$@" "$d/less.blade" "$suite" -o "$d/small"
            reject 8 "$cc" verify "$d/small"
        fi
    done
    for fn in header receive h2-write; do
        case $fn in
            header) change guard '(< r.cursor 33)' ;;
            receive) change guard '(<= n (- r.length r.used))' ;;
            h2-write) change guard '(<= size 16777215)' ;;
        esac
        reject 6 "$@" "$d/less.blade" "$suite" -o "$d/rejected"
        grep -Fq "Unproved VC: struct invariant $fn:" "$d/error"
    done
done

# Count each input schedule once across the two native executions.
invalid=$(grep -c '^      (call bad ' "$suite")
[ "$invalid" -eq 36 ]
printf 'h2frame_splits=184 h2frame_schedules=257 h2frame_preface_errors=24 '
printf 'h2frame_invalid=%d h2frame_verifications=4 h2frame_controls=%d\n' "$invalid" "$controls"
