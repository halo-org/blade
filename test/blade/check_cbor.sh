#!/bin/sh
# Check the complete codec and its vector runner in the native tiers.
case $0 in */*) . "${0%/*}/unit_common.sh" ;; *) . ./unit_common.sh ;; esac
lib=src/std/cbor.blade
utf=src/std/utf8.blade
suite=test/blade/std_cbor.blade
./check.sh --built "$bin" "$utf" "$lib" "$suite" >"$d/audit"
grep -Fxq 'trust Cbor' "$d/audit"
expect_miss 'expected a zero-heap, pure CBOR module' grep -Eq '[(]axiom |[(]uses .*linux|[(]heap [1-9]' "$lib"

# The audit reports contract status separately from structural cost checks.
# Passing the vectors is not a proof of the RFC predicates.
"$bin/blade_rel" audit --status "$utf" "$lib" >"$d/status"
grep -Fxq 'export fn Cbor.cbor-valid' "$d/status"

reject() {
    expected=$1 status=0
    shift
    "$@" 2>"$d/error" || status=$?
    if [ "$status" != "$expected" ] || [ -e "$d/rejected" ]; then
        cat "$d/error" >&2
        echo "$mode $fn: expected exit $expected and no published image" >&2
        exit 1
    fi
    if [ "$expected" = 8 ]; then grep -Fq 'CFG peak requires' "$d/error"; fi
    controls=$((controls+1))
}

controls=0
for mode in --mode=dev build --mode=release; do
    rm -f "$d/test"
    cc=$bin/blade_rel
    if [ "$mode" = --mode=dev ]; then cc=$bin/blade1; fi
    "$cc" "$mode" --nonfunc --invariants "$utf" "$lib" "$suite" -o "$d/test"
    verify_both 0 "$d/test"
    "$d/test"
    if [ "$mode" = --mode=release ]; then continue; fi
    while read -r tag fn rest; do
        [ "$tag" = '(fn' ] || continue
        lower_bound "$fn" steps <"$lib" >"$d/reduced.blade"
        reject 53 "$cc" "$mode" --nonfunc "$utf" "$d/reduced.blade" "$suite" -o "$d/rejected"
        grep -Fxq "steps budget: $fn" "$d/error"
        lower_bound "$fn" stack <"$lib" >"$d/reduced.blade"
        if [ "$mode" = build ]; then
            reject 8 "$cc" build --nonfunc "$utf" "$d/reduced.blade" "$suite" -o "$d/rejected"
        else
            "$cc" "$mode" --nonfunc "$utf" "$d/reduced.blade" "$suite" -o "$d/$mode.$fn"
            [ -s "$d/$mode.$fn" ]
            reject 8 "$cc" verify "$d/$mode.$fn"
        fi
    done <"$lib"
done

# Count the shared vectors only once. Mutate all initial octets and all
# one-byte text payloads, then try each extended width on six major types.
appendix=0 accepted=0 fn=
while read -r tag name hex result; do
    if [ "$tag" = '(fn' ]; then fn=$name; fi
    if [ "$fn:$tag:$name" = 'appendix:(call:vector' ]; then
        appendix=$((appendix+1))
        if [ "$result" = 'true)' ]; then accepted=$((accepted+1)); fi
    fi
done <"$suite"
[ "$appendix:$accepted" = 82:37 ]
functions=$(grep -c '^  (fn ' "$lib") || exit $?
[ "$controls" -eq $((4 * functions)) ]
printf 'cbor_appendix=%d cbor_mutations=%d cbor_bound_controls=%d\n' \
    "$appendix" "$((2*256 + 6*4))" "$controls"
