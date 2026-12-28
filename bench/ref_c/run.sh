#!/bin/sh
set -eu
cd "$(dirname "$0")"
export LC_ALL=C
. ../metrics.sh
tool=ref_c cpu=${CPU:-5}
workloads='quicksort sha256 byte_scan sexpr_parse btree_ops simd_dot sat_tiny mini_compile'
usage() {
    echo "usage: $0 [--csv|--json] [workload]"
    echo "workloads: $workloads"
    echo 'Requires gcc, clang and static libc. simd_dot uses 800 MB of input.'
    echo 'Compile and run pinned to CPU 5 (override with CPU).'
    echo 'compile_ms: median of three builds including static link and strip.'
    echo 'binary_bytes: entire stripped executable including harness and libc.'
    echo 'runtime_ms: median of five kernel runs after one warmup, without setup or checksum.'
    echo 'throughput: items per second at the median runtime.'
}
format=--csv
case "${1-}" in
    --help) usage; exit 0 ;;
    --csv|--json) format=$1; shift ;;
esac
if [ "$#" -gt 0 ]; then
    valid=no
    for name in $workloads; do
        if [ "$name" = "$1" ]; then valid=yes; fi
    done
    if [ "$#" != 1 ] || [ "$valid" = no ]; then usage >&2; exit 2; fi
    workloads=$1
fi
[ "$cpu" != auto ] || die 'expected a CPU number'
pin_cpu
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cc -std=c11 -pedantic -Wall -Wextra -Werror -O3 compile.c -o "$tmp/compile"
if [ "$format" = --json ]; then
    echo '['
else
    echo 'workload,variant,items,unit,checksum,runtime_ms,throughput,binary_bytes,compile_ms'
fi
first=yes
for name in $workloads; do
    for variant in gcc-O3 gcc-O3-native clang-O3; do
        case $variant in
            gcc-O3)        set -- gcc -O3 ;;
            gcc-O3-native) set -- gcc -O3 -march=native ;;
            clang-O3)      set -- clang -O3 ;;
        esac
        ms=$("$tmp/compile" "$@" -std=c11 -pedantic -Wall -Wextra -Werror -static -s \
             main.c "$name.c" -o "$tmp/$name")
        if [ "$format" = --json ] && [ "$first" = no ]; then echo ','; fi
        "$tmp/$name" "$name" "$variant" "$ms" "$format"
        first=no
    done
done
if [ "$format" = --json ]; then echo ']'; fi
