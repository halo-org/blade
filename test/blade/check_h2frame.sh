#!/bin/sh
case $0 in */*) . "${0%/*}/unit_common.sh" ;; *) . ./unit_common.sh ;; esac
lib=src/std/h2frame.blade
suite=test/blade/std_h2frame.blade
./check.sh --built "$bin" "$lib" "$suite" >/dev/null

# The scalar byte decoders have checkable contracts. The protocol state
# transitions use struct invariants and executable assertions, not a claim
# that the source-only audit proves the entire protocol.
"$bin/blade_rel" audit --status "$lib" >"$d/status"
grep -Fq 'ensures [proved] (<= result 16777215)' "$d/status"
grep -Fq 'requires [proved] (== (len p) 4)' "$d/status"
grep -Fq 'ensures [proved] (<= result 0xffffffff)' "$d/status"

# The same assertion text occurs in multiple functions. Delete only the
# named guard in the current function and verify a single edit.
remove_guard() {
    active=no changed=0
    while IFS= read -r line; do
        case $line in
            "  (fn $fn"|"  (fn $fn "*) active=yes ;;
            '  (fn '*) active=no ;;
            *"(assert $1)"*)
                if [ "$active" = yes ]; then changed=$((changed+1)); continue; fi ;;
        esac
        printf '%s\n' "$line"
    done <"$lib" >"$d/less.blade"
    [ "$changed" -eq 1 ]
}

reject() {
    expected=$1 rc=0
    shift
    "$@" 2>"$d/error" || rc=$?
    if [ "$rc" -ne "$expected" ] || [ -e "$d/rejected" ]; then
        cat "$d/error" >&2
        echo "$mode $fn: expected exit $expected, got $rc" >&2
        exit 1
    fi
    if [ "$expected" = 8 ]; then grep -Fq 'CFG peak requires' "$d/error"; fi
    controls=$((controls+1))
}

controls=0
for mode in --mode=dev build; do
    rm -f "$d/test"
    cc=$bin/blade1
    if [ "$mode" = build ]; then cc=$bin/blade_rel; fi
    set -- "$cc" "$mode" --nonfunc --invariants
    "$@" "$lib" "$suite" -o "$d/test"
    verify_both 0 "$d/test"
    "$d/test"
    for fn in reset h2-init h2-limit magic length-byte word32 shape settings fragment \
        check-payload accepted balance h2-credit header transfer receive h2-read \
        h2-end flags-mask emit encode h2-write; do
        lower_bound "$fn" steps <"$lib" >"$d/less.blade"
        reject 53 "$@" "$d/less.blade" "$suite" -o "$d/rejected"
        grep -Fxq "steps budget: $fn" "$d/error"
        lower_bound "$fn" stack <"$lib" >"$d/less.blade"
        if [ "$mode" = build ]; then
            reject 8 "$@" "$d/less.blade" "$suite" -o "$d/rejected"
        else
            "$@" "$d/less.blade" "$suite" -o "$d/$mode.$fn"
            [ -s "$d/$mode.$fn" ]
            reject 8 "$cc" verify "$d/$mode.$fn"
        fi
    done
    for fn in header receive h2-write; do
        case $fn in
            header) remove_guard '(< r.cursor 33)' ;;
            receive) remove_guard '(<= n (- r.length r.used))' ;;
            h2-write) remove_guard '(<= size 16777215)' ;;
        esac
        reject 6 "$@" "$d/less.blade" "$suite" -o "$d/rejected"
        grep -Fq "Unproved VC: struct invariant $fn:" "$d/error"
    done
done

# Count each input schedule once across the two native executions.
invalid=$(grep -c '^      (call bad ' "$suite") || exit $?
[ "$invalid" -eq 36 ]
printf 'h2frame_splits=184 h2frame_schedules=257 h2frame_preface_errors=24 '
printf 'h2frame_invalid=%d h2frame_verifications=4 h2frame_controls=%d\n' "$invalid" "$controls"
