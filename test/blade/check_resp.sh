#!/bin/sh
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
bin=${1:-build}
if [ ! -x "$bin/blade_rel" ]; then ./bootstrap.sh "$bin"; fi
d=$(mktemp -d "$bin/resp.XXXXXXXX")
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
lib=src/std/resp.blade
suite=test/blade/std_resp.blade
./check.sh --built "$bin" "$lib" "$suite" >"$d/view"
grep -Fxq 'trust Resp' "$d/view"
grep -Fxq 'trust TestResp' "$d/view"
# Source audit covers the three scalar posts. The build checks below
# separately enforce reader invariants, heap, steps and native stack.
"$bin/blade_rel" audit --status "$lib" >"$d/status"
[ "$(grep -Fc '  ensures [proved] (<= result 65535)' "$d/status")" -eq 3 ]

reject() {
    expected=$1 status=0
    shift
    "$@" 2>"$d/error" || status=$?
    if [ "$status" -ne "$expected" ] || [ -e "$d/bad" ]; then
        cat "$d/error" >&2
        echo "$mode $fn: expected exit $expected without publication, got $status" >&2
        exit 1
    fi
    controls=$((controls + 1))
}

reduce() {
    active=no
    while IFS= read -r line; do
        case $line in
            "  (fn $fn"|"  (fn $fn "*) active=yes ;;
            '    (bounds '*)
                if [ "$active" = yes ]; then
                    tail=${line#*"($1 "}
                    value=${tail%%")"*}
                    line=${line%"$tail"}$((value-1))${tail#"$value"}
                    active=no
                fi ;;
        esac
        printf '%s\n' "$line"
    done <"$lib" >"$d/less.blade"
}

controls=0 audits=0
for mode in --mode=dev build; do
    cc=$bin/blade1
    if [ "$mode" = build ]; then cc=$bin/blade_rel; fi
    "$cc" "$mode" --nonfunc --invariants "$lib" "$suite" -o "$d/test"
    "$bin/blade1" verify "$d/test"
    "$bin/blade_rel" verify "$d/test"
    audits=$((audits + 2))
    "$d/test"

    # Delete one guard per invariant update, including push and pop.
    for field in r.depth top r.count r.frame; do
        case $field in
            r.depth|top) fn=accept ;;
            r.count) fn=decimal ;;
            r.frame) fn=scan ;;
        esac
        grep -Fv "(assert (< $field " "$lib" >"$d/less.blade"
        reject 6 "$cc" "$mode" --invariants "$d/less.blade" "$suite" -o "$d/bad"
        grep -Fq "Unproved VC: struct invariant $fn:" "$d/error"
    done

    # Reduce each library bound by one without changing executable code.
    for fn in aggregate accept begin decimal consume scan resp-read valid digits item encode resp-size resp-write; do
        reduce steps
        reject 53 "$cc" "$mode" --nonfunc "$d/less.blade" "$suite" -o "$d/bad"
        grep -Fxq "steps budget: $fn" "$d/error"
        reduce stack
        if [ "$mode" = build ]; then
            reject 8 "$cc" build --nonfunc "$d/less.blade" "$suite" -o "$d/bad"
        else
            "$cc" "$mode" --nonfunc "$d/less.blade" "$suite" -o "$d/small"
            reject 8 "$cc" verify "$d/small"
        fi
    done
done
# Exercise tuned Release too, without claiming machine verification of it.
"$bin/blade_rel" --mode=release --nonfunc --invariants "$lib" "$suite" -o "$d/test"
"$d/test"
# Count each schedule once, not once per build: 139 bytes plus both ends,
# single-byte replay, 64 seeded schedules and 111 proper nonempty prefixes.
printf 'resp_splits=140 resp_schedules=65 resp_truncations=111 resp_octets=256 resp_audits=%d resp_controls=%d\n' \
    "$audits" "$controls"
