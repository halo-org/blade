#!/bin/sh
# No host parser or generator. Run the same event, split and retry checks
# in both raw modes and in an audited Release build.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
bin=${1:-build}
[ -x "$bin/blade_rel" ] || ./bootstrap.sh "$bin"
d=$(mktemp -d "$bin/json.XXXXXXXX")
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
lib=src/std/json.blade
runner=test/blade/std_json.blade
set -- src/std/utf8.blade src/std/io.blade
./check.sh --built "$bin" "$@" "$lib" "$runner" >"$d/audit"
grep -Fxq 'trust Json' "$d/audit"

# Check a one-step or one-byte reduction on each public entry point.
reduce() {
    selected=no
    while IFS= read -r line; do
        case $line in
            "  (fn $1 "*|"  (fn $1") selected=yes ;;
            '    (bounds '*)
                if [ "$selected" = yes ]; then
                    tail=${line#*"($2 "}
                    value=${tail%%")"*}
                    line=${line%"$tail"}$((value-1))${tail#"$value"}
                    selected=no
                fi ;;
        esac
        printf '%s\n' "$line"
    done <"$lib" >"$d/reduced"
}
reject() {
    expected=$1 rc=0
    shift
    "$@" 2>"$d/err" || rc=$?
    if [ "$rc" != "$expected" ] || [ -e "$d/rejected" ]; then
        cat "$d/err" >&2
        echo "$mode $fn: expected rejection $expected, got $rc" >&2
        exit 1
    fi
}
images=0 steps=0 stacks=0
for mode in --mode=dev --mode=release build; do
    cc=$bin/blade_rel
    if [ "$mode" = --mode=dev ]; then cc=$bin/blade1; fi
    "$cc" "$mode" --nonfunc "$@" "$lib" "$runner" -o "$d/test"
    "$bin/blade1" verify "$d/test"
    "$bin/blade_rel" verify "$d/test"
    "$d/test"
    images=$((images+1))
    for fn in json-init json-next json-write json-complete; do
        reduce "$fn" steps
        reject 53 "$cc" "$mode" --nonfunc "$@" "$d/reduced" "$runner" -o "$d/rejected"
        grep -Fxq "steps budget: $fn" "$d/err"
        steps=$((steps+1))
        reduce "$fn" stack
        if [ "$mode" = build ]; then
            reject 8 "$cc" build --nonfunc "$@" "$d/reduced" "$runner" -o "$d/rejected"
        else
            "$cc" "$mode" --nonfunc "$@" "$d/reduced" "$runner" -o "$d/small"
            reject 8 "$cc" verify "$d/small"
        fi
        stacks=$((stacks+1))
    done
done
printf 'json_images=%d json_step_controls=%d json_stack_controls=%d\n' "$images" "$steps" "$stacks"
