#!/bin/sh
export CDPATH=
. "${0%/*}/unit_common.sh"
. test/blade/check_common.sh
lib=src/std/csv.blade
suite=test/blade/std_csv.blade
./check.sh --built "$bin" "$lib" "$suite" >/dev/null

reject() {
    expected=$1 status=0
    shift
    "$@" 2>"$d/error" || status=$?
    if [ "$status" -ne "$expected" ]; then
        cat "$d/error" >&2
        echo "$mode $fn: expected exit $expected, got $status" >&2
        exit 1
    fi
    controls=$((controls+1))
}

controls=0
for mode in --mode=dev build; do
    cc=$bin/blade1
    if [ "$mode" = build ]; then cc=$bin/blade_rel; fi
    "$cc" "$mode" --nonfunc "$lib" "$suite" -o "$d/test"
    verify_both 0 "$d/test"
    "$d/test"
    for fn in allowed advance fragment csv-read csv-size csv-write; do
        lower_bound "$fn" steps <"$lib" >"$d/less.blade"
        reject 53 "$cc" "$mode" --nonfunc "$d/less.blade" "$suite" -o "$d/rejected"
        test ! -e "$d/rejected"
        grep -Fxq "steps budget: $fn" "$d/error"
        lower_bound "$fn" stack <"$lib" >"$d/less.blade"
        if [ "$mode" = build ]; then
            reject 8 "$cc" build --nonfunc "$d/less.blade" "$suite" -o "$d/rejected"
            test ! -e "$d/rejected"
        else
            "$cc" "$mode" --nonfunc "$d/less.blade" "$suite" -o "$d/small"
            reject 8 "$cc" verify "$d/small"
        fi
    done
done
# Count each byte and each split once, not once per compiler. The five
# round-trip cases check every split before the final delimiter byte.
printf 'csv_values=256 csv_splits=%d csv_controls=%d\n' "$((4+3+12+8+6))" "$controls"
