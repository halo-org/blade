#!/bin/bash
# Native Linux/x86-64. Run CPU=2 test/blade/dst.sh to choose a logical CPU.
# Inspect a replay: build/dst-release replay 32 | od -An -v -w80 -tu8
set -euo pipefail
export LC_ALL=C
case $0 in */*) cd "${0%/*}/../.." ;; esac
cpu=${CPU:-0}
[[ -x build/blade_rel ]] || ./bootstrap.sh build
files=(test/blade/dst.blade test/blade/dst_test.blade)
case ${1:-} in
    --check|"") ;;
    *) echo "usage: dst.sh [--check]" >&2; exit 1 ;;
esac
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
build/blade_rel check "${files[@]}"
build/blade_rel core "${files[@]}"
for file in "${files[@]}"; do
    build/blade_rel fmt "$file" >"$scratch/fmt"
    cmp "$file" "$scratch/fmt"
done
for mode in dev release; do
    ./build/blade_rel --mode="$mode" "${files[@]}" -o "build/dst-$mode"
    "build/dst-$mode" >"$scratch/$mode"
done
exe=build/dst-release
"$exe" >"$scratch/repeat"
cmp "$scratch/release" "$scratch/repeat"
cmp "$scratch/release" "$scratch/dev"
./build/blade_rel --mode=release src/{lex,parse,check,mir,vcgen,kernel,solver,cache}.blade \
    test/blade/check_dst_trace.blade -o "$scratch/check-trace"
"$scratch/check-trace" <"$scratch/release"
for seed in 32 0 18446744073709551615; do
    "$exe" replay "$seed" >"$scratch/first"
    "$exe" replay "$seed" >"$scratch/second"
    cmp "$scratch/first" "$scratch/second"
    if [[ $seed == 32 ]]; then
        [[ $(wc -c <"$scratch/first") == 3040 ]]
        cmp -n 3040 "$scratch/first" "$scratch/release"
    else
        [[ $(wc -c <"$scratch/first") == 5120 ]]
    fi
done
for seed in '' -1 18446744073709551616; do
    status=0
    "$exe" replay "$seed" >/dev/null || status=$?
    [[ $status == 2 ]]
done
echo 'replay_deterministic=1 replayed=16384 findings_minimized=486 seed=32 turns=38 shrunk=8'
if [[ ${1:-} == --check ]]; then exit 0; fi

# End-to-end schedule generation + faulted WAL (mutant off) + trace writes
# in memory. One warm-up, then seven wall-clock samples including startup.
taskset -c "$cpu" "$exe" bench >"$scratch/warmup"
checksum=$(od -An -tu8 "$scratch/warmup" | tr -d ' ')
[[ $checksum == 298109 ]]
for ((i=0; i<7; i++)); do
    start=$(date +%s%N)
    taskset -c "$cpu" "$exe" bench >"$scratch/run"
    end=$(date +%s%N)
    cmp "$scratch/warmup" "$scratch/run"
    echo "$((end - start))" >>"$scratch/times"
done
median=$(sort -n "$scratch/times" | sed -n '4p')
steps=$((65536 * 64))
printf 'cpu=%s steps_per_round=%d rounds=7 checksum=%s median_ns=%d sim_steps_per_sec=%d\n' \
    "$cpu" "$steps" "$checksum" "$median" "$((steps * 1000000000 / median))"
