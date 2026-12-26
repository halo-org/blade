#!/bin/sh
case $0 in */*) . "${0%/*}/unit_common.sh" ;; *) . ./unit_common.sh ;; esac
lib=src/std/timer.blade
suite=test/blade/std_timer.blade
./check.sh --built "$bin" "$lib" "$suite" >"$d/audit"
grep -Fxq 'trust Timers' "$d/audit"
expect_miss 'unexpected capability in Timers' grep -Eq '\(axiom |\(trust |\(uses .*linux' "$d/audit"

# Each run checks three streams of 16384 operations against an independent
# insertion log, including the entire heap representation after every step.
images=0 audits=0 controls=0
for mode in --mode=dev build --mode=release; do
    rm -f "$d/image"
    cc=$bin/blade_rel
    if [ "$mode" = --mode=dev ]; then cc=$bin/blade1; fi
    "$cc" "$mode" --nonfunc --invariants "$lib" "$suite" -o "$d/image"
    # The raw tuned tier checks execution parity, not machine certification.
    if [ "$mode" != --mode=release ]; then
        verify_both 0 "$d/image"
        audits=$((audits+2))
    fi
    "$d/image"
    images=$((images+1))
done

# Corrupt one update in the actual module. Require a preservation failure,
# not just a malformed program or a later step/stack budget rejection.
for target in schedule:allocated schedule:count schedule:serial cancel:count; do
    fn=${target%:*} field=${target#*:}
    selected=no changed=0
    while IFS= read -r line; do
        case $line in
            "  (fn $fn "*) selected=yes ;;
            '  (fn '*) selected=no ;;
            *"(set! q.$field "*)
                if [ "$selected" = yes ]; then
                    line="      (set! q.$field 0xffffffffffffffff)"
                    changed=$((changed+1))
                fi ;;
        esac
        printf '%s\n' "$line"
    done <"$lib" >"$d/invalid.blade"
    [ "$changed" -eq 1 ]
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
    lower_bound sift "$bound" <"$lib" >"$d/short.blade"
    status=0
    "$cc" build --nonfunc "$d/short.blade" "$suite" -o "$d/bad" 2>"$d/error" || status=$?
    [ ! -e "$d/bad" ] || exit 1
    case $bound in
        steps) [ "$status" -eq 53 ]; grep -Fxq 'steps budget: sift' "$d/error" ;;
        stack) [ "$status" -eq 8 ]; grep -Fq 'CFG peak requires' "$d/error" ;;
    esac
    controls=$((controls+1))
done
printf 'timer_images=%d timer_audits=%d timer_controls=%d\n' "$images" "$audits" "$controls"
