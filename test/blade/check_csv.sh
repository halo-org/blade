#!/bin/sh
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
bin=${1:-build}
if [ ! -x "$bin/blade_rel" ]; then ./bootstrap.sh "$bin"; fi
lib=src/std/csv.blade
suite=test/blade/std_csv.blade
./check.sh --built "$bin" "$lib" "$suite" >/dev/null
d=$(mktemp -d "$bin/csv.XXXXXXXX")
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM

# Reduce a single cost by one without changing executable code.
reduce() {
    active=no
    while IFS= read -r line; do
        case $line in
            "  (fn $fn"|"  (fn $fn "*) active=yes ;;
            "    (bounds "*)
                if [ "$active" = yes ]; then
                    tail=${line#*"($1 "}
                    value=${tail%%")"*}
                    line=${line%"$tail"}$((value-1))${tail#"$value"}
                    active=no
                fi ;;
        esac
        printf '%s\n' "$line"
    done <"$lib"
}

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
    "$bin/blade1" verify "$d/test"
    "$bin/blade_rel" verify "$d/test"
    "$d/test"
    for fn in allowed advance fragment csv-read csv-size csv-write; do
        reduce steps >"$d/less.blade"
        reject 53 "$cc" "$mode" --nonfunc "$d/less.blade" "$suite" -o "$d/rejected"
        test ! -e "$d/rejected"
        grep -Fxq "steps budget: $fn" "$d/error"
        reduce stack >"$d/less.blade"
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
