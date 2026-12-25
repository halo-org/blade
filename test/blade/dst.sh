#!/bin/sh
# Native Linux/x86-64. Run CPU=2 test/blade/dst.sh to choose a logical CPU.
# Inspect a replay: build/dst-release replay 32 | od -An -v -w80 -tu8
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
case $#:${1:-} in
    0:|1:--check) ;;
    *) echo 'usage: dst.sh [--check]' >&2; exit 1 ;;
esac
[ -x build/blade_rel ] || ./bootstrap.sh build
./test/blade/check_dst.sh build --keep
if [ "$#" = 1 ]; then exit 0; fi

die() { printf 'dst: %s\n' "$*" >&2; exit 1; }
. ./bench/metrics.sh
cpu=${CPU:-auto}
pin_cpu
scratch=$(mktemp -d build/dst-bench.XXXXXXXX)
trap 'rm -rf "$scratch"' 0
trap 'exit 1' HUP INT TERM
build_timer build/blade_rel "$scratch/timer"

# The benchmark writes a single little-endian u64. Check the warmup against
# the expected value, then compare every timed run with that exact output.
checksum=298109
n=$checksum
for byte in 1 2 3 4 5 6 7 8; do
    printf '%b' "$(printf '\\0%03o' "$((n % 256))")"
    n=$((n / 256))
done >"$scratch/expected"
build/dst-release bench >"$scratch/warmup"
cmp "$scratch/expected" "$scratch/warmup"
set --
while [ "$#" -lt 7 ]; do
    start=$("$scratch/timer")
    build/dst-release bench >"$scratch/run"
    end=$("$scratch/timer")
    [ "$end" -gt "$start" ]
    cmp "$scratch/warmup" "$scratch/run"
    set -- "$@" "$((end - start))"
done
median=$(median_ns "$@")
steps=$((65536 * 64))
printf 'cpu=%s steps_per_round=%d rounds=%d checksum=%s median_ns=%d sim_steps_per_sec=%d\n' \
    "$cpu" "$steps" "$#" "$checksum" "$median" "$((steps * 1000000000 / median))"
