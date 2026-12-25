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
case $cpu in
    auto)
        cpu=$(awk '/^Cpus_allowed_list:/ {sub(/[-,].*/, "", $2); print $2}' /proc/self/status)
        taskset -pc "$cpu" $$ >/dev/null 2>&1 || cpu=unpinned ;;
    ''|*[!0-9]*) die 'expected a CPU number' ;;
    *) taskset -pc "$cpu" $$ >/dev/null || die "cannot pin CPU $cpu" ;;
esac

tmp=$(mktemp -d build/bench.XXXXXX)
trap 'rm -rf "$tmp"' 0
trap 'exit 1' HUP INT TERM

# Keep failed subprocesses visible (no pipelines). Compare checksums as strings,
# including leading zeros, before incorporating any trial in the median.
measure() {
    : >"$tmp/results"
    i=0
    while [ "$i" -lt "$trials" ]; do
        "$@" >>"$tmp/results" || die "$name: $1 failed on trial $((i+1))"
        i=$((i+1))
    done
    awk -v name="$name" -v sum="$expected" -v trials="$trials" -v args="$#" '
        BEGIN { FS = args == 1 ? " " : "," }
        {
            if (args == 1 && NF == 3 && $2 ~ /^ms=/) { t=substr($2,4); hash=$3 }
            else if (args == 5 && NF == 9 && $2 == "gcc-O3") { t=$6; hash=$5 }
            else exit 1
            if ($1 != name || "x" hash != "x" sum || t !~ /^[0-9]+[.][0-9]+$/ || t+0 <= 0) exit 1
            for (j=NR; j>1 && times[j-1] > t+0; --j) times[j]=times[j-1]
            times[j]=t+0
        }
        END {
            if (NR != trials || !(NR in times)) exit 1
            printf "%.6f", (times[int((NR+1)/2)] + times[int((NR+2)/2)]) / 2
        }' "$tmp/results" || { cat "$tmp/results" >&2; die "$name: bad result; expected $expected"; }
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
while read -r name expected; do
    "$compiler" --mode=release "bench/blade/$name.blade" "bench/blade/native/$name.blade" \
        bench/blade/lib/*.blade -o "$tmp/$name" || die "$name: compilation failed"
    ms=$(measure "$tmp/$name")
    set -- "$name" "$(wc -c <"$tmp/$name")" "$ms" "$expected"
    if [ "$compare" = yes ]; then
        gcc -O3 -std=c11 bench/ref_c/main.c "bench/ref_c/$name.c" -o "$tmp/ref"
        ref=$(measure "$tmp/ref" "$name" gcc-O3 0 --csv)
        set -- "$@" "$ref" "$(awk -v r="$ref" -v b="$ms" 'BEGIN { printf "%.3fx", r/b }')"
    fi
    printf "$row\n" "$@"
    passed=$((passed+1))
done <<'CASES'
quicksort d6fd6e2255493875
sha256 281e519df3077b55
byte_scan 21d407726658f7cb
sexpr_parse 0a4d58d31c295137
btree_ops f6db51fbaddc45a4
simd_dot 00000000c54602aa
sat_tiny ffb6a6c13b6e5208
mini_compile c8e78958eef6414b
CASES
[ "$passed" -eq 8 ] || die "only ran $passed of 8 workloads"
echo '8/8 checksums verified'
