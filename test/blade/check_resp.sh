#!/bin/sh
case $0 in */*) . "${0%/*}/unit_common.sh" ;; *) . ./unit_common.sh ;; esac
lib=src/std/resp.blade
suite=test/blade/std_resp.blade
./check.sh --built "$bin" "$lib" "$suite" >"$d/view"
grep -Fxq 'trust Resp' "$d/view"
grep -Fxq 'trust TestResp' "$d/view"
# Source audit covers the three scalar posts. The build checks below
# separately enforce reader invariants, heap, steps and native stack.
"$bin/blade_rel" audit --status "$lib" >"$d/status"
expect_output 3 grep -Fc '  ensures [proved] (<= result 65535)' "$d/status"

reject() {
    expected=$1 status=0
    shift
    "$@" 2>"$d/error" || status=$?
    if [ "$status" -ne "$expected" ] || [ -e "$d/bad" ]; then
        cat "$d/error" >&2
        echo "$mode $fn: expected exit $expected without publication, got $status" >&2
        exit 1
    fi
    if [ "$expected" = 8 ]; then grep -Fq 'CFG peak requires' "$d/error"; fi
    controls=$((controls + 1))
}

controls=0 audits=0
for mode in --mode=dev build; do
    rm -f "$d/test"
    cc=$bin/blade1
    if [ "$mode" = build ]; then cc=$bin/blade_rel; fi
    "$cc" "$mode" --nonfunc --invariants "$lib" "$suite" -o "$d/test"
    verify_both 0 "$d/test"
    audits=$((audits + 2))
    "$d/test"

    # Delete one guard per invariant update, including push and pop.
    for field in r.depth top r.count r.frame; do
        case $field in
            r.depth|top) fn=accept ;;
            r.count) fn=decimal ;;
            r.frame) fn=scan ;;
        esac
        expect_output 1 grep -Fc "(assert (< $field " "$lib"
        grep -Fv "(assert (< $field " "$lib" >"$d/less.blade"
        reject 6 "$cc" "$mode" --invariants "$d/less.blade" "$suite" -o "$d/bad"
        grep -Fq "Unproved VC: struct invariant $fn:" "$d/error"
    done

    # Reduce each library bound by one without changing executable code.
    for fn in aggregate accept begin decimal consume scan resp-read valid digits item encode resp-size resp-write; do
        lower_bound "$fn" steps <"$lib" >"$d/less.blade"
        reject 53 "$cc" "$mode" --nonfunc "$d/less.blade" "$suite" -o "$d/bad"
        grep -Fxq "steps budget: $fn" "$d/error"
        lower_bound "$fn" stack <"$lib" >"$d/less.blade"
        if [ "$mode" = build ]; then
            reject 8 "$cc" build --nonfunc "$d/less.blade" "$suite" -o "$d/bad"
        else
            "$cc" "$mode" --nonfunc "$d/less.blade" "$suite" -o "$d/$mode.$fn"
            [ -s "$d/$mode.$fn" ]
            reject 8 "$cc" verify "$d/$mode.$fn"
        fi
    done
done
# Exercise explicit Release independently.
rm -f "$d/test"
"$bin/blade_rel" --mode=release --nonfunc --invariants "$lib" "$suite" -o "$d/test"
"$d/test"
verify_both 0 "$d/test"
audits=$((audits + 2))
# Count each schedule once, not once per build: 139 bytes plus both ends,
# single-byte replay, 64 seeded schedules and 111 proper nonempty prefixes.
printf 'resp_splits=140 resp_schedules=65 resp_truncations=111 resp_octets=256 resp_audits=%d resp_controls=%d\n' \
    "$audits" "$controls"
