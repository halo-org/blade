#!/bin/sh
set -eu
case $0 in */*) . "${0%/*}/check_common.sh" ;; *) . ./check_common.sh ;; esac
check_root
case $# in
    0) bin=build; ./bootstrap.sh "$bin" ;;
    1) bin=$1 ;;
    *) echo 'usage: check_utf8.sh [bootstrap-directory]' >&2; exit 1 ;;
esac
lib=src/std/utf8.blade
test=test/blade/std_utf8.blade
./check.sh --built "$bin" "$lib" "$test" >/dev/null
check_workspace

reject() {
    expected=$1 status=0
    shift
    "$@" 2>"$d/err" || status=$?
    if [ "$status" -ne "$expected" ] || [ -e "$d/rejected" ]; then
        cat "$d/err" >&2
        echo "$mode $fn: expected exit $expected, got $status" >&2
        exit 1
    fi
    if [ "$expected" = 8 ]; then grep -Fq 'CFG peak requires' "$d/err"; fi
    controls=$((controls + 1))
}

controls=0
for mode in dev release; do
    case $mode in dev) cc=$bin/blade1 ;; release) cc=$bin/blade_rel ;; esac
    "$cc" --mode="$mode" --nonfunc "$lib" "$test" -o "$d/$mode"
    verify_both 0 "$d/$mode"
    "$d/$mode"
    for fn in append-tail decode-scalar count-scalars validate-utf8; do
        lower_bound "$fn" steps <"$lib" >"$d/reduced.blade"
        reject 53 "$cc" --mode="$mode" --nonfunc "$d/reduced.blade" "$test" -o "$d/rejected"
        grep -Fxq "steps budget: $fn" "$d/err"
        lower_bound "$fn" stack <"$lib" >"$d/reduced.blade"
        if [ "$mode" = release ]; then
            reject_release "$cc" "$d/rejected" --nonfunc "$d/reduced.blade" "$test" 2>"$d/err"
            grep -Fq 'CFG peak requires' "$d/err"
            controls=$((controls+1))
        else
            "$cc" --mode="$mode" --nonfunc "$d/reduced.blade" "$test" -o "$d/$mode.$fn"
            [ -s "$d/$mode.$fn" ]
            reject 8 "$cc" verify "$d/$mode.$fn"
        fi
    done
done
# Count the common assertions once. Each wire vector checks all three APIs.
vectors=$((27 + 77 + 3 * 192))
printf 'utf8_code_points=%d utf8_checks=%d utf8_controls=%d\n' 1114112 "$((3 * vectors + 11))" "$controls"
