#!/bin/sh
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
bin=${1:-build}
if [ ! -x "$bin/blade_rel" ]; then ./bootstrap.sh "$bin"; fi
d=$(mktemp -d "$bin/timers.XXXXXXXX")
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
lib=src/std/timer.blade
suite=test/blade/std_timer.blade
./check.sh --built "$bin" "$lib" "$suite" >"$d/audit"
grep -Fxq 'trust Timers' "$d/audit"
if grep -Eq '\(axiom |\(trust |\(uses .*linux' "$d/audit"; then exit 1; fi

# Each run checks three streams of 16384 operations against an independent
# insertion log, including the entire heap representation after every step.
images=0 audits=0 controls=0
for mode in --mode=dev build --mode=release; do
    cc=$bin/blade_rel
    if [ "$mode" = --mode=dev ]; then cc=$bin/blade1; fi
    "$cc" "$mode" --nonfunc --invariants "$lib" "$suite" -o "$d/image"
    # The raw tuned tier checks execution parity, not machine certification.
    if [ "$mode" != --mode=release ]; then
        "$bin/blade1" verify "$d/image"
        "$bin/blade_rel" verify "$d/image"
        audits=$((audits+2))
    fi
    "$d/image"
    images=$((images+1))
done

# Corrupt one update in the actual module. Require a preservation failure,
# not just a malformed program or a later step/stack budget rejection.
for target in schedule:allocated schedule:count schedule:serial cancel:count; do
    fn=${target%:*} field=${target#*:}
    selected=no
    while IFS= read -r line; do
        case $line in
            "  (fn $fn "*) selected=yes ;;
            '  (fn '*) selected=no ;;
            *"(set! q.$field "*)
                if [ "$selected" = yes ]; then line="      (set! q.$field 0xffffffffffffffff)"; fi ;;
        esac
        printf '%s\n' "$line"
    done <"$lib" >"$d/invalid.blade"
    for flag in --invariants --nonfunc; do
        status=0
        "$cc" build "$flag" "$d/invalid.blade" "$suite" -o "$d/bad" 2>"$d/error" || status=$?
        [ "$status" -eq 6 ] && [ ! -e "$d/bad" ] || exit 1
        grep -Fq "Unproved VC: struct invariant $fn:" "$d/error"
        controls=$((controls+1))
    done
done

# Pin both independently enforced bounds on the common heap repair path.
for bound in steps stack; do
    selected=no
    while IFS= read -r line; do
        case $line in
            '  (fn sift '*) selected=yes ;;
            '    (bounds '*)
                if [ "$selected" = yes ]; then
                    stack=${line#*'(stack '}
                    stack=${stack%%')'*}
                    steps=${line##* }
                    steps=${steps%%')'*}
                    case $bound in
                        steps) steps=$((steps-1)) ;;
                        stack) stack=$((stack-1)) ;;
                    esac
                    line="    (bounds (stack $stack) (heap 0) (steps $steps))"
                    selected=no
                fi ;;
        esac
        printf '%s\n' "$line"
    done <"$lib" >"$d/short.blade"
    status=0
    "$cc" build --nonfunc "$d/short.blade" "$suite" -o "$d/bad" 2>"$d/error" || status=$?
    [ ! -e "$d/bad" ] || exit 1
    case $bound in
        steps) [ "$status" -eq 53 ]; grep -Fxq 'steps budget: sift' "$d/error" ;;
        stack) [ "$status" -eq 8 ] ;;
    esac
    controls=$((controls+1))
done
printf 'timer_images=%d timer_audits=%d timer_controls=%d\n' "$images" "$audits" "$controls"
