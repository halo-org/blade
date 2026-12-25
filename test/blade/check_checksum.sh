#!/bin/sh
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
d=$(mktemp -d)
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
bin=${1:-$d/build}
if [ "$#" = 0 ]; then ./bootstrap.sh "$bin"; fi
lib=src/std/checksum.blade
vectors=test/blade/std_checksum.blade
./check.sh --built "$bin" "$lib" "$vectors" >/dev/null

runs=0
for mode in --mode=dev build --mode=release; do
    cc=$bin/blade_rel
    if [ "$mode" = --mode=dev ]; then cc=$bin/blade1; fi
    "$cc" "$mode" --nonfunc "$lib" "$vectors" -o "$d/strict"
    "$cc" "$mode" "$lib" "$vectors" -o "$d/plain"
    cmp "$d/strict" "$d/plain"
    # Verify both Dev and the audited Release build with each verifier.
    # Raw optimized Release is an additional functional parity check.
    if [ "$mode" != --mode=release ]; then
        "$bin/blade1" verify "$d/strict"
        "$bin/blade_rel" verify "$d/strict"
    fi
    "$d/strict"
    runs=$((runs + 1))
done

# The exact structural ceilings must reject every one-step reduction.
controls=0
while read -r tag name rest; do
    [ "$tag" = '(fn' ] || continue
    reduce=no
    while IFS= read -r line; do
        case $line in
            "  (fn $name "*) reduce=yes ;;
            '    (bounds '*)
                if [ "$reduce" = yes ]; then
                    steps=${line##* }
                    steps=${steps%%')'*}
                    printf '%s %d))\n' "${line% *}" "$((steps - 1))"
                    reduce=no
                    continue
                fi ;;
        esac
        printf '%s\n' "$line"
    done <"$lib" >"$d/short.blade"
    code=0
    "$bin/blade_rel" build --nonfunc "$d/short.blade" "$vectors" \
        -o "$d/rejected" 2>"$d/error" || code=$?
    if [ "$code" != 53 ] || [ -e "$d/rejected" ] || ! grep -Fxq "steps budget: $name" "$d/error"; then
        cat "$d/error" >&2
        echo "expected rejection of reduced $name budget" >&2
        exit 1
    fi
    controls=$((controls + 1))
done <"$lib"
[ "$controls" = 17 ]

# Four algorithms, four fixed vectors, one check per prefix and per split.
printf 'checksum_vectors=%d checksum_prefixes=%d checksum_splits=%d checksum_controls=%d\n' \
    "$((runs * 4 * 4))" "$((runs * 4 * 513))" "$((runs * 4 * 513 * 514 / 2))" "$controls"
