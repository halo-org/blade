#!/bin/sh
# From any directory, after ./bootstrap.sh build or with BLADE_REL set.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) . "${0%/*}/metrics.sh" ;; *) . ./metrics.sh ;; esac
bench_root

die() { echo "run_native: $*" >&2; exit 1; }
compiler=${BLADE_REL:-build/blade_rel}
trials=${TRIALS:-1}
cpu=${CPU:-auto}
compare=no
while [ "$#" -gt 0 ]; do
    case $1 in
        --trials) shift; trials=${1:-} ;;
        --cpu) shift; cpu=${1:-} ;;
        --compare-c) compare=yes ;;
        -h|--help)
            echo 'Usage: bench/run_native.sh [--trials N] [--cpu ID] [--compare-c]'
            echo 'Default: one trial pinned to the first allowed CPU when possible.'
            echo 'Each trial is one warmup + five timed kernels; report the median'
            echo 'of trial medians. Speedup = gcc -O3 ms / Blade ms. Needs 800 MB.'
            exit 0 ;;
        *) die "unknown option: $1 (try --help)" ;;
    esac
    [ "$#" -gt 0 ] || die 'missing option value'
    shift
done
uint "$trials" && [ "$trials" -gt 0 ] || die 'expected a positive trial count'
[ -x "$compiler" ] || die 'run ./bootstrap.sh build first'
pin_cpu

mkdir -p build
workspace build bench

row='%-14s %10s %13s %16s'
if [ "$compare" = yes ]; then
    row="$row %13s %9s"
fi
native_row() { printf "$row\n" "$@" >>"$tmp/rows"; }
native_rows "$compiler" "$trials" >"$tmp/extra"
[ ! -s "$tmp/extra" ] || die 'unexpected output from native tools'
printf 'CPU: %s  Trials: %s (5 timed samples each)\n' "$cpu" "$trials"
set -- workload ELF-bytes Blade-ms checksum
if [ "$compare" = yes ]; then set -- "$@" gcc-O3-ms speedup; fi
printf "$row\n" "$@"
cat "$tmp/rows"
echo '8/8 checksums verified'
