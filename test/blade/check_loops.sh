#!/bin/bash
# Exercise the emitted code and its checked scalar versions.
set -eu
cd "$(dirname "$0")/../.."
export LC_ALL=C
cc=${1:-build/blade_rel}
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
for mode in dev release; do
    "$cc" --mode="$mode" test/blade/leaf_ops.blade -o "$d/leaf"
    "$d/leaf"
    "$cc" --mode="$mode" bench/blade/lib/{bits32,load8,splat8}.blade \
        test/blade/loop_check.blade -o "$d/test"
    if [[ $mode == release ]]; then
        grep -aqF $'\x48\x8d\x04\x80' "$d/leaf"
        grep -aqF $'\x40\x84\xc6' "$d/leaf"
        grep -aqF $'\x99\x29\xd0\xd1\xf8\x48\x63\xc8' "$d/test"
        grep -aqF $'\xc4\xc1\x40\x58\xff' "$d/test"
        grep -aqF $'\x0f\x4d\xc2' "$d/leaf"
        grep -aqF $'\x80\x3c\x0e' "$d/test"
        grep -aqF $'\x0f\x50\xd3' "$d/test"
        grep -aqF $'\xc4\xe2\x75' "$d/test"
        grep -aqF $'\xc5\xfc\x58\xc4' "$d/test"
        grep -aqF $'\x48\xb8\xff\x5a\x33\x84\x07' "$d/test"
        grep -aqF $'\x48\x0f\xa3\xfe' "$d/test"
    fi
    "$d/test"
    for args in 'short' 'short float' 'bad search count' 'shadow loop index locally' \
        'write loop index past end' 'bad tag in the lookup table' \
        'bad key in the lookup table range' 'one byte short in the lookup table case' \
        'starting after end of text in lookup table case' \
        'scan past the slice before the limit in byte loop' \
        'one short float at the end of the last split group' \
        'field lower 3 4 5 6 7 8 9 10 11 12' \
        'field wide 3 4 5 6 7 8 9 10 11 12 13' \
        'field upper 3 4 5 6 7 8 9 10 11 12 13 14' \
        'lazy divisor 3 4 5 6 7 8 9 10 11 12 13 14 15' \
        'scale upper 3 4 5 6 7 8 9 10 11 12 13 14 15 16'; do
        status=0
        "$d/test" $args || status=$?
        [[ $status -eq 255 ]]
    done
done
