#!/bin/sh
# Emit the same bodies with the target's ABI and measured budgets.
set -efu
base=${0%/*}
cc=${2:-build/blade_rel}
case ${1:-} in
    wasm32|arm64) source=$base/color.blade ;;
    linux) source=$base/app.blade ;;
    *) echo "usage: $0 wasm32|arm64|linux [BLADE]" >&2; exit 1 ;;
esac
# Prove the complete pure module before projecting the callable ABI.
"$cc" audit --strict "$base/color.blade" >/dev/null
while IFS= read -r line; do
    case $line in
        '  (pure)') continue ;;
        '  (export run Line Letters)') line='  (export run)' ;;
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
            line="    (bounds (stack $stack) (heap 0) (steps $steps))" ;;
    esac
    printf '%s\n' "$line"
done <"$source"
