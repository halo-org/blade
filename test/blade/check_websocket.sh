#!/bin/sh
case $0 in */*) . "${0%/*}/unit_common.sh" ;; *) . ./unit_common.sh ;; esac
utf8=src/std/utf8.blade
lib=src/std/websocket.blade
suite=test/blade/std_websocket.blade
./check.sh --built "$bin" "$utf8" "$lib" "$suite" >/dev/null

# A pure chain has empty trust sections, no axioms and no Linux effects.
"$bin/blade_rel" audit "$utf8" "$lib" "$suite" >"$d/audit"
grep '^trust ' "$d/audit" >"$d/trust"
printf '%s\n' 'trust Utf8' 'trust WebSocket' 'trust TestWebSocket' >"$d/expected"
cmp "$d/expected" "$d/trust"
expect_miss 'unexpected capability in WebSocket' grep -E 'linux|[(](axiom|trust)' "$d/audit"

reject() {
    expected=$1 status=0
    shift
    "$@" 2>"$d/error" || status=$?
    if [ "$status" -ne "$expected" ] || [ -e "$d/rejected" ]; then
        cat "$d/error" >&2
        echo "$mode $fn: expected exit $expected, got $status" >&2
        exit 1
    fi
    if [ "$expected" = 8 ]; then grep -Fq 'CFG peak requires' "$d/error"; fi
    controls=$((controls+1))
}

controls=0
for mode in --mode=dev --mode=release build; do
    rm -f "$d/test"
    cc=$bin/blade_rel
    if [ "$mode" = --mode=dev ]; then cc=$bin/blade1; fi
    "$cc" "$mode" --nonfunc "$utf8" "$lib" "$suite" -o "$d/test"
    verify_both 0 "$d/test"
    "$d/test"
    for fn in ws-mask ws-read ws-start ws-write; do
        lower_bound "$fn" steps <"$lib" >"$d/less.blade"
        reject 53 "$cc" "$mode" --nonfunc "$utf8" "$d/less.blade" "$suite" -o "$d/rejected"
        grep -Fxq "steps budget: $fn" "$d/error"
        lower_bound "$fn" stack <"$lib" >"$d/less.blade"
        if [ "$mode" = --mode=release ]; then
            reject_release "$cc" "$d/rejected" --nonfunc "$utf8" "$d/less.blade" "$suite" 2>"$d/error"
            grep -Fq 'CFG peak requires' "$d/error"
            controls=$((controls+1))
        elif [ "$mode" = build ]; then
            reject 8 "$cc" build --nonfunc "$utf8" "$d/less.blade" "$suite" -o "$d/rejected"
        else
            "$cc" "$mode" --nonfunc "$utf8" "$d/less.blade" "$suite" -o "$d/$mode.$fn"
            [ -s "$d/$mode.$fn" ]
            reject 8 "$cc" verify "$d/$mode.$fn"
        fi
    done
done
# Count distinct split positions, round trips and malformed frames only once.
rejections=$(grep -c '^ *[(]call malformed ' "$suite") || exit $?
roundtrips=$(grep -c '^ *[(]call roundtrip ' "$suite") || exit $?
test "$rejections" -gt 0
test "$roundtrips" -gt 0
printf 'ws_splits=135 ws_roundtrips=%d ws_rejections=%d ws_controls=%d\n' \
    "$roundtrips" "$rejections" "$controls"
