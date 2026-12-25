#!/bin/sh
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
case $# in
    0) bin=build; ./bootstrap.sh "$bin" ;;
    1) bin=$1 ;;
    *) echo 'usage: check_utf8.sh [bootstrap-directory]' >&2; exit 1 ;;
esac
lib=src/std/utf8.blade
test=test/blade/std_utf8.blade
./check.sh --built "$bin" "$lib" "$test" >/dev/null
d=$(mktemp -d)
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM

# Lower a single declared resource by one. The other bounds and all
# executable source remain unchanged.
reduce() {
    active=no
    while IFS= read -r line; do
        case $line in
            "  (fn $1 "*) active=yes ;;
            "    (bounds "*)
                if [ "$active" = yes ]; then
                    tail=${line#*"($2 "}
                    value=${tail%%")"*}
                    line=${line%"$tail"}$((value - 1))${tail#"$value"}
                    active=no
                fi ;;
        esac
        printf '%s\n' "$line"
    done <"$lib"
}

reject() {
    expected=$1 status=0
    shift
    "$@" 2>"$d/err" || status=$?
    if [ "$status" -ne "$expected" ]; then
        cat "$d/err" >&2
        echo "$mode $fn: expected exit $expected, got $status" >&2
        exit 1
    fi
    controls=$((controls + 1))
}

controls=0
for mode in dev release; do
    case $mode in dev) cc=$bin/blade1 ;; release) cc=$bin/blade_rel ;; esac
    "$cc" --mode="$mode" --nonfunc "$lib" "$test" -o "$d/$mode"
    "$bin/blade1" verify "$d/$mode"
    "$bin/blade_rel" verify "$d/$mode"
    "$d/$mode"
    for fn in append-tail decode-scalar count-scalars validate-utf8; do
        reduce "$fn" steps >"$d/reduced.blade"
        reject 53 "$cc" --mode="$mode" --nonfunc "$d/reduced.blade" "$test" -o "$d/rejected"
        [ ! -e "$d/rejected" ]
        reduce "$fn" stack >"$d/reduced.blade"
        "$cc" --mode="$mode" --nonfunc "$d/reduced.blade" "$test" -o "$d/small"
        reject 8 "$cc" verify "$d/small"
    done
done
# Count the common assertions once. Each wire vector checks all three APIs.
vectors=$((27 + 77 + 3 * 192))
printf 'utf8_code_points=%d utf8_checks=%d utf8_controls=%d\n' 1114112 "$((3 * vectors + 11))" "$controls"
