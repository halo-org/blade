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
        grep -aqF $'\x0f\x4d\xc2' "$d/leaf"
        grep -aqF $'\x0f\x94\xc0\x08\xc2' "$d/test"
        grep -aqF $'\x85\xd2\x48\x0f\x45\xc1' "$d/test"
        grep -aqF $'\x80\x3c\x0e' "$d/test"
        grep -aqF $'\x0f\x50\xd3' "$d/test"
        grep -aqF $'\xc4\xe2\x75' "$d/test"
        grep -aqF $'\xc5\xfc\x58\xc4' "$d/test"
        grep -aqF $'\x48\xb8\xff\x5a\x33\x84\x07' "$d/test"
        grep -aqF $'\x0f\xb6\x81' "$d/test"
        grep -aqF $'\x81\xffrun' "$d/test"
        grep -aqF $'\x40\x0f\x94\xc7\x8d\x4c\x39\x02' "$d/test"
        grep -aqF $'\x48\x0f\xa3\xfe' "$d/test"
        grep -aqF $'\x80\x3c\x08\x2e' "$d/test"
        grep -aqF $'\x6b\xc9\x79' "$d/test"
        grep -aqF $'\x0f\xb6\x3c\x08\x81\xef\x41' "$d/test"
        grep -aqF $'\x80\x3c\x08x\x0f\x85' "$d/test"
    fi
    "$d/test"
    for args in 'short' 'short float' 'bad search count' 'shadow loop index locally' \
        'write loop index past end' 'bad tag in the lookup table' \
        'bad key in the lookup table range' 'one byte short in the lookup table case' \
        'starting after end of text in lookup table case' \
        'scan past the slice before the limit in byte loop' \
        'short common prefix cannot match any alternative even at position zero' \
        'unknown key matches the first byte but none of the remaining bytes' \
        'position outside the slice must fail even if its end would wrap around' \
        'nested condition chooses a trapping slice read when neither safe alternative has been selected'; do
        status=0
        "$d/test" $args || status=$?
        [[ $status -eq 255 ]]
    done
    # Short scans, shift past width, wrapped index and prefix misses.
    # Radix ceiling, missing terminator and below-base table key.
    # Guarded prefix misses, wrapping index and unterminated sentinel.
    for n in {15..27}; do
        args=()
        for ((i=0;i<n;i++)); do args+=(x); done
        status=0
        "$d/test" "${args[@]}" || status=$?
        [[ $status -eq 255 ]]
    done
done
