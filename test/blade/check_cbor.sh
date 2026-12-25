#!/bin/sh
# Check the complete codec and its vector runner in the native tiers.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
bin=${1:-build}
if [ ! -x "$bin/blade_rel" ]; then ./bootstrap.sh "$bin"; fi
lib=src/std/cbor.blade
utf=src/std/utf8.blade
suite=test/blade/std_cbor.blade
d=$(mktemp -d "$bin/cbor.XXXXXXXX")
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
./check.sh --built "$bin" "$utf" "$lib" "$suite" >"$d/audit"
grep -Fxq 'trust Cbor' "$d/audit"
if grep -Eq '[(]axiom |[(]uses .*linux|[(]heap [1-9]' "$lib"; then
    echo 'expected a zero-heap, pure CBOR module' >&2
    exit 1
fi

# The audit reports contract status separately from structural cost checks.
# Passing the vectors is not a proof of the RFC predicates.
"$bin/blade_rel" audit --status "$lib" >"$d/status"
grep -Fxq 'export fn Cbor.cbor-valid' "$d/status"

# Shorten exactly one declared bound without changing the executable body.
reduce() {
    active=no
    while IFS= read -r line; do
        case $line in
            "  (fn $fn"|"  (fn $fn "*) active=yes ;;
            '    (bounds '*)
                if [ "$active" = yes ]; then
                    tail=${line#*"($1 "}
                    value=${tail%%')'*}
                    line=${line%"$tail"}$((value-1))${tail#"$value"}
                    active=no
                fi ;;
        esac
        printf '%s\n' "$line"
    done <"$lib" >"$d/reduced.blade"
}
reject() {
    expected=$1 status=0
    shift
    "$@" 2>"$d/error" || status=$?
    if [ "$status" != "$expected" ] || [ -e "$d/rejected" ]; then
        cat "$d/error" >&2
        echo "$mode $fn: expected exit $expected and no published image" >&2
        exit 1
    fi
    controls=$((controls+1))
}

controls=0
for mode in --mode=dev build --mode=release; do
    cc=$bin/blade_rel
    if [ "$mode" = --mode=dev ]; then cc=$bin/blade1; fi
    "$cc" "$mode" --nonfunc --invariants "$utf" "$lib" "$suite" -o "$d/test"
    "$bin/blade1" verify "$d/test"
    "$bin/blade_rel" verify "$d/test"
    "$d/test"
    if [ "$mode" = --mode=release ]; then continue; fi
    while read -r tag fn rest; do
        [ "$tag" = '(fn' ] || continue
        reduce steps
        reject 53 "$cc" "$mode" --nonfunc "$utf" "$d/reduced.blade" "$suite" -o "$d/rejected"
        grep -Fxq "steps budget: $fn" "$d/error"
        reduce stack
        if [ "$mode" = build ]; then
            reject 8 "$cc" build --nonfunc "$utf" "$d/reduced.blade" "$suite" -o "$d/rejected"
        else
            "$cc" "$mode" --nonfunc "$utf" "$d/reduced.blade" "$suite" -o "$d/small"
            reject 8 "$cc" verify "$d/small"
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
[ "$controls" -gt 0 ]
printf 'cbor_appendix=%d cbor_mutations=%d cbor_bound_controls=%d\n' \
    "$appendix" "$((2*256 + 6*4))" "$controls"
