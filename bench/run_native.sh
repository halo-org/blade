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
native_mode=--mode=release
workload=
while [ "$#" -gt 0 ]; do
    case $1 in
        --trials) shift; trials=${1:-} ;;
        --cpu) shift; cpu=${1:-} ;;
        --compare-c) compare=yes ;;
        --checked) native_mode=build ;;
        --workload) shift; workload=${1:-}; [ -n "$workload" ] || die 'expected a workload name' ;;
        -h|--help)
            echo 'Usage: bench/run_native.sh [--checked] [--workload NAME] [--trials N] [--cpu ID] [--compare-c]'
            echo 'Default: raw --mode=release (no final audit), one trial on first allowed CPU if possible.'
            echo '--checked: use blade build instead. Report audit refusals without timings.'
            echo '--workload: run one name from bench/blade/checksums.txt.'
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
refused_row() {
    set -- "$1" refused - -
    if [ "$compare" = yes ]; then set -- "$@" - -; fi
    native_row "$@"
}
native_rows "$compiler" "$trials" "$native_mode" "$workload" >"$tmp/extra"
[ ! -s "$tmp/extra" ] || die 'unexpected output from native tools'
printf 'CPU: %s  Trials: %s (5 timed samples each)  Native: %s\n' "$cpu" "$trials" "$native_label"
set -- workload ELF-bytes Blade-ms checksum
if [ "$compare" = yes ]; then set -- "$@" gcc-O3-ms speedup; fi
printf "$row\n" "$@"
cat "$tmp/rows"
printf '%s\n' "$native_summary"
