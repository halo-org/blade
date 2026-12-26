#!/bin/sh
# No host parser or generator. Run the same event, split and retry checks
# in Dev and both audited Release modes.
case $0 in */*) . "${0%/*}/unit_common.sh" ;; *) . ./unit_common.sh ;; esac
lib=src/std/json.blade
runner=test/blade/std_json.blade
set -- src/std/utf8.blade src/std/io.blade
./check.sh --built "$bin" "$@" "$lib" "$runner" >"$d/audit"
grep -Fxq 'trust Json' "$d/audit"

reject() {
    expected=$1 rc=0
    shift
    "$@" 2>"$d/err" || rc=$?
    if [ "$rc" != "$expected" ] || [ -e "$d/rejected" ]; then
        cat "$d/err" >&2
        echo "$mode $fn: expected rejection $expected, got $rc" >&2
        exit 1
    fi
    if [ "$expected" = 8 ]; then grep -Fq 'CFG peak requires' "$d/err"; fi
}
images=0 steps=0 stacks=0
for mode in --mode=dev --mode=release build; do
    rm -f "$d/test"
    cc=$bin/blade_rel
    if [ "$mode" = --mode=dev ]; then cc=$bin/blade1; fi
    "$cc" "$mode" --nonfunc "$@" "$lib" "$runner" -o "$d/test"
    verify_both 0 "$d/test"
    "$d/test"
    images=$((images+1))
    for fn in json-init json-next json-write json-complete; do
        lower_bound "$fn" steps <"$lib" >"$d/reduced"
        reject 53 "$cc" "$mode" --nonfunc "$@" "$d/reduced" "$runner" -o "$d/rejected"
        grep -Fxq "steps budget: $fn" "$d/err"
        steps=$((steps+1))
        lower_bound "$fn" stack <"$lib" >"$d/reduced"
        if [ "$mode" = --mode=release ]; then
            reject_release "$cc" "$d/rejected" --nonfunc "$@" "$d/reduced" "$runner" 2>"$d/err"
            grep -Fq 'CFG peak requires' "$d/err"
        elif [ "$mode" = build ]; then
            reject 8 "$cc" build --nonfunc "$@" "$d/reduced" "$runner" -o "$d/rejected"
        else
            "$cc" "$mode" --nonfunc "$@" "$d/reduced" "$runner" -o "$d/$mode.$fn"
            [ -s "$d/$mode.$fn" ]
            reject 8 "$cc" verify "$d/$mode.$fn"
        fi
        stacks=$((stacks+1))
    done
done
printf 'json_images=%d json_step_controls=%d json_stack_controls=%d\n' "$images" "$steps" "$stacks"
