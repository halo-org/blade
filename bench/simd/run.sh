#!/bin/bash
# Linux x86-64 (AVX2, FMA and BMI2), Bash 5. Run from the repository root.
set -eu
export LC_ALL=C
compiler=${1:-build/bootstrap/blade_rel}
cpu=${CPU:-$(awk '/Cpus_allowed_list/{split($2,a,/[-,]/); print a[1]}' /proc/self/status)}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
for flag in avx2 fma bmi2; do
    grep -qw "$flag" /proc/cpuinfo || { echo "missing $flag" >&2; exit 77; }
done

# The programs also run independently, with no arguments, to emit one checksum.
# With a control pipe, time only run() and the pipe round trip, excluding input
# preparation and checksum. Discard one warmup; report all five timed samples.
bench() {
    local name=$1 checksum=$2 pass start finish elapsed ack result pid median
    local -a samples=()
    "$compiler" --mode=release bench/simd/harness.blade "bench/simd/$name.blade" -o "$tmp/$name"
    coproc KERNEL { exec taskset -c "$cpu" "$tmp/$name" bench; }
    pid=$KERNEL_PID
    exec 3<&${KERNEL[0]} 4>&${KERNEL[1]}
    read -r ack <&3
    [[ $ack == '!' ]]
    for pass in 0 1 2 3 4 5; do
        start=$EPOCHREALTIME
        printf . >&4
        read -r ack <&3
        finish=$EPOCHREALTIME
        [[ $ack == '!' ]]
        elapsed=$((${finish/./} - ${start/./}))
        ((elapsed > 0))
        if ((pass)); then samples+=("$elapsed"); fi
    done
    read -r result <&3
    exec 3<&- 4>&-
    wait "$pid"
    [[ $result == "$checksum" ]]
    median=$(printf '%s\n' "${samples[@]}" | sort -n | sed -n 3p)
    printf '%s cpu=%s checksum=%s median_ms=%d.%03d bytes=%d samples_us=%s\n' \
        "$name" "$cpu" "$result" "$((median/1000))" "$((median%1000))" \
        "$(stat -c%s "$tmp/$name")" "${samples[*]}"
}

for mode in dev release; do
    "$compiler" --mode="$mode" bench/simd/check.blade -o "$tmp/check"
    taskset -c "$cpu" "$tmp/check"
done
bench byte_scan 21d407726658f7cb
bench simd_dot 00000000c54602aa
bench sha256 281e519df3077b55
