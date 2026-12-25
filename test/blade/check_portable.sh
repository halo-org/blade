#!/bin/sh
# Check the same Filter source against fixed output bytes on all three targets.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
bin=${1:-build}
if [ ! -x "$bin/blade_rel" ]; then ./bootstrap.sh "$bin"; fi
blade=$bin/blade_rel
src=examples/portable
d=$(mktemp -d "$bin/portable.XXXXXXXX")
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
checks=0
runs=0
v8=0
use_node=0
if command -v node >/dev/null 2>&1; then use_node=1; fi

"$blade" --mode=dev test/arm64/sim.blade -o "$d/sim"
"$blade" --mode=release test/wasm32_native/validate_wasm.blade -o "$d/validate"

compile() {
    kernel=$src/$1.blade
    host=$src/host.blade
    "$blade" core "$kernel" "$host"
    "$blade" audit --strict "$kernel" "$host" >"$d/audit"
    grep -q '^proved_clauses=4 unproved_clauses=0 ' "$d/audit"
    checks=$((checks + 1))
    "$bin/blade1" --mode=dev --nonfunc "$kernel" "$host" -o "$d/dev"
    "$blade" build --nonfunc "$kernel" "$host" -o "$d/release"
    "$blade" verify "$d/dev"
    "$blade" verify "$d/release"
    checks=$((checks + 2))
    # Raw Release is an output comparison, not a verified image.
    "$blade" --mode=release --nonfunc "$kernel" "$host" -o "$d/raw"
    for target in arm64 wasm32; do
        "$blade" build --target="$target" "$kernel" -o "$d/$target"
        for stage in blade0 blade1; do
            "$bin/$stage" build --target="$target" "$kernel" -o "$d/other"
            cmp "$d/$target" "$d/other"
            checks=$((checks + 1))
        done
    done
    "$d/sim" "$d/arm64" "$d/arm" --linux >/dev/null
    "$d/validate" "$d/wasm32"
    checks=$((checks + 1))
}

# Read regular files so every host receives the same 32 KiB block boundaries.
compare() {
    for image in dev release raw arm; do
        "$d/$image" <"$d/input" >"$d/out"
        cmp "$d/want" "$d/out" || { echo "$kernel: $image mismatch" >&2; exit 1; }
        runs=$((runs + 1))
    done
    if [ "$use_node" = 1 ]; then
        node "$src/host.mjs" "$d/wasm32" <"$d/input" >"$d/out"
        cmp "$d/want" "$d/out" || { echo "$kernel: V8 mismatch" >&2; exit 1; }
        v8=$((v8 + 1))
    fi
}

sample() {
    printf '%b' "$1" >"$d/input"
    printf '%b' "$2" >"$d/want"
    compare
}

compile adler32
sample '' ''
sample a '\0000\0142\0000\0142'
sample Wikipedia '\0021\0346\0003\0230'
sample 123456789 '\0011\0036\0001\0336'
sample '\0000\0377\0200\0001\n' '\0005\0215\0001\0213'
# 32768 ASCII zeros wrap both sums. A second block must reset them.
printf '%032768d' 0 >"$d/input"
printf '\205\372\001\151' >"$d/want"
compare
printf a >>"$d/input"
printf '\000\142\000\142' >>"$d/want"
compare

compile utf8
sample '' ''
sample 'hello\0000\0177' '\0001'
# Smallest and largest scalars of each width, including the surrogate gap.
sample '\0302\0200\0337\0277\0340\0240\0200\0355\0237\0277\0356\0200\0200\0357\0277\0277' '\0001'
sample '\0360\0220\0200\0200\0364\0217\0277\0277' '\0001'
# Stray and missing continuations, overlong forms, surrogate and out of range.
for invalid in '\0200' '\0342\0202' '\0302x' '\0300\0200' '\0340\0237\0277' \
    '\0360\0217\0277\0277' '\0355\0240\0200' '\0364\0220\0200\0200' '\0365\0200\0200\0200'; do
    sample "$invalid" '\0000'
done
# A scalar straddling two independent blocks is invalid in both.
printf '%032767d\302\200' 0 >"$d/input"
printf '\000\000' >"$d/want"
compare

printf 'portable_checks=%s portable_runs=%s portable_v8_runs=%s\n' "$checks" "$runs" "$v8"
if [ "$use_node" = 0 ]; then echo 'V8 skipped: node not found'; fi
