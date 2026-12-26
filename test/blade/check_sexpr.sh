#!/bin/sh
# Check the parser and its complete event runner in the two audited tiers.
export CDPATH=
. "${0%/*}/unit_common.sh"
. test/blade/check_common.sh
lib=src/std/sexpr.blade
test=test/blade/std_sexpr.blade
./check.sh --built "$bin" "$lib" "$test" >"$d/audit"
grep -Fxq 'trust Sexpr' "$d/audit"

# Lower exactly one declared bound by one. The unmodified program must
# pass, a short step budget must fail in Direct and a short stack in TVal.
images=0 steps_count=0 stack_count=0
for tier in --mode=dev build; do
    cc=$bin/blade_rel
    if [ "$tier" = --mode=dev ]; then cc=$bin/blade1; fi
    "$cc" "$tier" --nonfunc "$lib" "$test" -o "$d/runner"
    verify_both 0 "$d/runner"
    "$d/runner"
    images=$((images+1))
    for fn in sexpr-init quoted scan-byte finish sexpr-next; do
        lower_bound "$fn" steps <"$lib" >"$d/short.blade"
        status=0
        "$cc" "$tier" --nonfunc "$d/short.blade" "$test" -o "$d/rejected" 2>"$d/error" || status=$?
        [ "$status" = 53 ] && [ ! -e "$d/rejected" ] || exit 1
        grep -Fxq "steps budget: $fn" "$d/error"
        steps_count=$((steps_count+1))
        lower_bound "$fn" stack <"$lib" >"$d/short.blade"
        status=0
        if [ "$tier" = build ]; then
            "$cc" build --nonfunc "$d/short.blade" "$test" -o "$d/rejected" || status=$?
            [ ! -e "$d/rejected" ]
        else
            "$cc" --mode=dev --nonfunc "$d/short.blade" "$test" -o "$d/candidate"
            "$cc" verify "$d/candidate" || status=$?
        fi
        [ "$status" = 8 ] || { echo "expected stack rejection: $fn" >&2; exit 1; }
        stack_count=$((stack_count+1))
    done
done
printf 'sexpr_images=%d sexpr_step_controls=%d sexpr_stack_controls=%d\n' \
    "$images" "$steps_count" "$stack_count"
