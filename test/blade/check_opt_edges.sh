#!/bin/sh
# Compare the published build with all three raw modes, including tuned loops.
set -eu
case $0 in */*) . "${0%/*}/check_common.sh" ;; *) . ./check_common.sh ;; esac
check_root
cc=${1:-build/blade_rel}
check_workspace
src=test/blade/opt_edge_cases.blade
"$cc" fmt "$src" >"$d/formatted"
cmp "$src" "$d/formatted"

# 18 sets of 18 quotient/remainder pairs, 66 lengths at five offsets,
# and four evaluation-order logs. Require full output even for the oracle.
bytes=$((18*18*16 + 66*5*100 + 4))
checks=0
controls=0
for mode in build dev release trace; do
    option=--mode=$mode
    if [ "$mode" = build ]; then option=build; fi
    rm -f "$d/test"
    "$cc" "$option" "$src" -o "$d/test"
    # The raw Release image uses AVX2 outside the native verifier's subset.
    # The published Release image and both scalar modes must verify.
    if [ "$mode" != release ]; then
        "$cc" verify "$d/test"
        checks=$((checks+1))
    fi
    # In local-words, x, y and last use one value. The loop header,
    # unlike y and last, has a second predecessor with a different RAX.
    if [ "$mode" = build ] || [ "$mode" = dev ]; then
        stores=$(printf '\110\211\105\370\110\211\105\360\110\211\105\350')
        grep -aqF "$stores" "$d/test" || {
            echo "$mode: expected three adjacent word stores" >&2
            exit 1
        }
        checks=$((checks+1))
    fi
    "$d/test" >"$d/$mode"
    expect_output "$bytes" wc -c <"$d/$mode"
    checks=$((checks+1))
    if [ "$mode" != build ]; then
        cmp "$d/build" "$d/$mode"
        checks=$((checks+1))
    fi
    # Argument count selects one independent boundary probe. A signal, a
    # normal return or a compiler failure must not count as a checked trap.
    set --
    for name in div-zero rem-zero min-div-neg-one shl32 shr63 shl64 \
        short-input short-output short-alias empty-scan radix-overflow missing-stop \
        index-end index-underflow array-end array-negative array-high large-end; do
        set -- "$@" "$name"
        status=0
        "$d/test" "$@" >"$d/control" || status=$?
        if [ "$status" -ne 255 ] || [ -s "$d/control" ]; then
            echo "$mode/$name: expected trap (255) without output, got $status" >&2
            exit 1
        fi
        controls=$((controls+1))
    done
    # One argument beyond the last probe must return normally.
    status=0
    "$d/test" "$@" extra || status=$?
    [ "$status" -eq 1 ] || { echo "$mode: unexpected trap outside probe range" >&2; exit 1; }
    checks=$((checks+1))
done
printf 'opt_edge_checks=%d opt_edge_controls=%d\n' "$checks" "$controls"
