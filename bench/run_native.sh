#!/bin/sh
# From any directory, after ./bootstrap.sh build or with BLADE_REL set.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/.." ;; *) cd .. ;; esac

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
case $trials in ''|0*|*[!0-9]*) die 'expected a positive trial count' ;; esac
[ -x "$compiler" ] || die 'run ./bootstrap.sh build first'
. ./bench/metrics.sh
pin_cpu

tmp=$(mktemp -d build/bench.XXXXXX)
trap 'rm -rf "$tmp"' 0
trap 'exit 1' HUP INT TERM

# Parse a complete Blade line or C CSV record. Both drivers report ms
# with six decimal places. Keep checksums as strings, even with leading zeros.
sample_ns() {
    set -f
    line=$("$@") || die "$name: $1 failed on trial $((i+1))"
    case $line in *'
'*) die "$name: too many result lines" ;; esac
    if [ "$#" = 1 ]; then
        set -- $line
        [ "$#" = 3 ] && [ "${2#ms=}" != "$2" ] || die "bad result: $line"
        time=${2#ms=} hash=$3
    else
        IFS=,
        set -- $line
        [ "$#" = 9 ] && [ "$2" = gcc-O3 ] || die "bad reference: $line"
        time=$6 hash=$5
    fi
    [ "$1:$hash" = "$name:$expected" ] || die "expected $name $expected, got $line"
    case $time in
        *[!0-9.]*|*.*.*|.*|0[0-9]*) die "bad time: $time" ;;
        *.??????) ns=$((${time%.*} * 1000000 + 1${time#*.} - 1000000)) ;;
        *) die "bad time: $time" ;;
    esac
    [ "$ns" -gt 0 ] || die "bad time: $time"
    printf '%s\n' "$ns"
}
measure() {
    times= i=0
    while [ "$i" -lt "$trials" ]; do
        ns=$(sample_ns "$@") || return 1
        times="$times $ns"
        i=$((i+1))
    done
    median_ns $times
}

printf 'CPU: %s  Trials: %s (5 timed samples each)\n' "$cpu" "$trials"
row='%-14s %10s %13s %16s'
if [ "$compare" = yes ]; then
    row="$row %13s %9s"
    printf "$row\n" workload ELF-bytes Blade-ms checksum gcc-O3-ms speedup
else
    printf "$row\n" workload ELF-bytes Blade-ms checksum
fi
passed=0
seen=' '
while read -r name expected; do
    case $name in ''|*[!a-z0-9_]*) die "invalid workload: $name" ;; esac
    case $seen in *" $name "*) die "duplicate workload: $name" ;; esac
    seen="$seen$name "
    "$compiler" --mode=release "bench/blade/$name.blade" "bench/blade/native/$name.blade" \
        bench/blade/lib/*.blade -o "$tmp/$name" || die "$name: compilation failed"
    elapsed=$(measure "$tmp/$name")
    set -- "$name" "$(wc -c <"$tmp/$name")" "$(ms "$elapsed")" "$expected"
    if [ "$compare" = yes ]; then
        gcc -O3 -std=c11 bench/ref_c/main.c "bench/ref_c/$name.c" -o "$tmp/ref"
        ref=$(measure "$tmp/ref" "$name" gcc-O3 0 --csv)
        ratio=$(((ref * 1000 + elapsed / 2) / elapsed))
        speedup=$(printf '%d.%03dx' "$((ratio / 1000))" "$((ratio % 1000))")
        set -- "$@" "$(ms "$ref")" "$speedup"
    fi
    printf "$row\n" "$@"
    passed=$((passed+1))
done <bench/blade/checksums.txt
[ "$passed" -eq 8 ] || die "only ran $passed of 8 workloads"
echo '8/8 checksums verified'
