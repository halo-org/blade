#!/bin/sh
# Emit the same bodies with the target's ABI and measured budgets.
set -efu
export LC_ALL=C CDPATH=
case $0 in */*) base=${0%/*} ;; *) base=. ;; esac
. "$base/../../test/blade/check_common.sh"
cc=${2:-$base/../../build/blade_rel}
case ${1:-}:$# in
    wasm32:[12]|arm64:[12]) source=$base/color.blade ;;
    linux:[12]) source=$base/app.blade ;;
    *) echo "usage: $0 wasm32|arm64|linux [BLADE]" >&2; exit 1 ;;
esac
# Prove the complete pure module before projecting the callable ABI.
check_workspace
"$cc" audit --strict "$base/color.blade" >"$d/proof"
grep '^pure Color ' "$d/proof" >/dev/null
grep -Fx 'export fn Color.run' "$d/proof" >/dev/null
grep '^proved_clauses=[1-9][0-9]* unproved_clauses=0 unproved_export_clauses=0 unproved_bounds=[0-9][0-9]*$' \
    "$d/proof" >/dev/null
"$cc" fmt "$source" >"$d/canonical"
cmp "$source" "$d/canonical" >&2
# A short read or missing declaration must not publish a partial projection.
bounds=0 pure=0 exports=0
while IFS= read -r line; do
    case $line in
        '  (pure)') pure=$((pure+1)); continue ;;
        '  (export run Line Letters)') exports=$((exports+1)); line='  (export run)' ;;
        '  (fn '*) name=${line#'  (fn '}; name=${name%% *} ;;
        '    (bounds '*)
            # Only Console costs change between memory and Linux handlers.
            steps=${line##*'(steps '}; steps=${steps%'))'}
            case $1:$name in
                linux:read-color) stack=96; steps=462 ;;
                linux:send-line) stack=104; steps=393 ;;
                linux:convert) stack=336; steps=1584 ;;
                linux:app) stack=424; steps=2072 ;;
                wasm32:normalize) stack=40 ;; arm64:normalize) stack=48 ;;
                wasm32:digit) stack=64 ;; arm64:digit) stack=112 ;;
                wasm32:decode) stack=108 ;; arm64:decode) stack=208 ;;
                wasm32:width|wasm32:report) stack=32 ;;
                arm64:width|arm64:report) stack=0 ;;
                wasm32:run) stack=140 ;; arm64:run) stack=288 ;;
                *) echo "no $1 budget for $name" >&2; exit 1 ;;
            esac
            bounds=$((bounds+1))
            line="    (bounds (stack $stack) (heap 0) (steps $steps))" ;;
    esac
    printf '%s\n' "$line"
done <"$d/canonical" >"$d/target"
case $1:$bounds:$pure:$exports in
    linux:4:0:0|arm64:6:1:1|wasm32:6:1:1) ;;
    *) echo "incomplete $1 projection" >&2; exit 1 ;;
esac
"$cc" fmt "$d/target" >"$d/repeat"
cmp "$d/target" "$d/repeat" >&2
cat "$d/target"
