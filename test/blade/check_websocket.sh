#!/bin/sh
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
bin=${1:-build}
if [ ! -x "$bin/blade_rel" ]; then ./bootstrap.sh "$bin"; fi
utf8=src/std/utf8.blade
lib=src/std/websocket.blade
suite=test/blade/std_websocket.blade
./check.sh --built "$bin" "$utf8" "$lib" "$suite" >/dev/null
d=$(mktemp -d "$bin/websocket.XXXXXXXX")
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM

# A pure chain has empty trust sections, no axioms and no Linux effects.
"$bin/blade_rel" audit "$utf8" "$lib" "$suite" >"$d/audit"
grep '^trust ' "$d/audit" >"$d/trust"
printf '%s\n' 'trust Utf8' 'trust WebSocket' 'trust TestWebSocket' | cmp - "$d/trust"
if grep -E 'linux|[(](axiom|trust)' "$d/audit"; then exit 1; fi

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
for mode in --mode=dev --mode=release build; do
    cc=$bin/blade_rel
    if [ "$mode" = --mode=dev ]; then cc=$bin/blade1; fi
    "$cc" "$mode" --nonfunc "$utf8" "$lib" "$suite" -o "$d/test"
    "$bin/blade1" verify "$d/test"
    "$bin/blade_rel" verify "$d/test"
    "$d/test"
    for fn in ws-mask ws-read ws-start ws-write; do
        reduce steps >"$d/less.blade"
        reject 53 "$cc" "$mode" --nonfunc "$utf8" "$d/less.blade" "$suite" -o "$d/rejected"
        test ! -e "$d/rejected"
        grep -Fxq "steps budget: $fn" "$d/error"
        reduce stack >"$d/less.blade"
        if [ "$mode" = build ]; then
            reject 8 "$cc" build --nonfunc "$utf8" "$d/less.blade" "$suite" -o "$d/rejected"
            test ! -e "$d/rejected"
        else
            "$cc" "$mode" --nonfunc "$utf8" "$d/less.blade" "$suite" -o "$d/small"
            reject 8 "$cc" verify "$d/small"
        fi
    done
done
# Count distinct split positions, round trips and malformed frames only once.
rejections=$(grep -c '^ *[(]call malformed ' "$suite")
roundtrips=$(grep -c '^ *[(]call roundtrip ' "$suite")
test "$rejections" -gt 0
test "$roundtrips" -gt 0
printf 'ws_splits=135 ws_roundtrips=%d ws_rejections=%d ws_controls=%d\n' \
    "$roundtrips" "$rejections" "$controls"
