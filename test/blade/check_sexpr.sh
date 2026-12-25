#!/bin/sh
# Check the parser and its complete event runner in the two audited tiers.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
bin=${1:-build}
if [ ! -x "$bin/blade_rel" ]; then ./bootstrap.sh "$bin"; fi
d=$(mktemp -d "$bin/sexpr.XXXXXXXX")
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
lib=src/std/sexpr.blade
test=test/blade/std_sexpr.blade
./check.sh --built "$bin" "$lib" "$test" >"$d/audit"
grep -Fxq 'trust Sexpr' "$d/audit"

# Lower exactly one declared bound by one. The unmodified program must
# pass, a short step budget must fail in Direct and a short stack in TVal.
reduce() {
    selected=no
    while IFS= read -r line; do
        case $line in
            "  (fn $1 "*|"  (fn $1") selected=yes ;;
            '    (bounds '*)
                if [ "$selected" = yes ]; then
                    stack=${line#*'(stack '}
                    stack=${stack%%')'*}
                    steps=${line##* }
                    steps=${steps%%')'*}
                    case $2 in
                        steps) steps=$((steps-1)) ;;
                        stack) stack=$((stack-1)) ;;
                    esac
                    printf '    (bounds (stack %d) (steps %d))\n' "$stack" "$steps"
                    selected=no
                    continue
                fi ;;
        esac
        printf '%s\n' "$line"
    done <"$lib" >"$d/short.blade"
}

images=0 steps_count=0 stack_count=0
for tier in --mode=dev build; do
    cc=$bin/blade_rel
    if [ "$tier" = --mode=dev ]; then cc=$bin/blade1; fi
    "$cc" "$tier" --nonfunc "$lib" "$test" -o "$d/runner"
    "$bin/blade1" verify "$d/runner"
    "$bin/blade_rel" verify "$d/runner"
    "$d/runner"
    images=$((images+1))
    for fn in sexpr-init quoted scan-byte finish sexpr-next; do
        reduce "$fn" steps
        status=0
        "$cc" "$tier" --nonfunc "$d/short.blade" "$test" -o "$d/rejected" 2>"$d/error" || status=$?
        [ "$status" = 53 ] && [ ! -e "$d/rejected" ] || exit 1
        grep -Fxq "steps budget: $fn" "$d/error"
        steps_count=$((steps_count+1))
        reduce "$fn" stack
        status=0
        if [ "$tier" = build ]; then
            "$cc" build --nonfunc "$d/short.blade" "$test" -o "$d/rejected" || status=$?
            [ ! -e "$d/rejected" ]
        else
            "$cc" --mode=dev --nonfunc "$d/short.blade" "$test" -o "$d/candidate"
            "$cc" verify "$d/candidate" || status=$?
        fi
        [ "$status" = 8 ] || { echo "expected stack rejection: $fn" >&2; exit 1; }
        stack_count=$((stack_count+1))
    done
done
printf 'sexpr_images=%d sexpr_step_controls=%d sexpr_stack_controls=%d\n' \
    "$images" "$steps_count" "$stack_count"
