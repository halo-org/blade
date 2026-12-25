#!/bin/sh
# Cold seed chain, byte-checked self-compiles and optional native workloads.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/.." ;; *) cd .. ;; esac

die() { printf 'scoreboard: %s\n' "$*" >&2; exit 1; }
samples=3
native=no
format=table
cpu=${CPU:-auto}
while [ "$#" -gt 0 ]; do
    case $1 in
        --cpu) shift; cpu=${1:-} ;;
        --samples) shift; samples=${1:-} ;;
        --native) native=yes ;;
        --csv) format=csv ;;
        --json) format=json ;;
        -h|--help)
            printf '%s\n' \
                'Usage: bench/scoreboard.sh [--cpu ID] [--samples N] [--native] [--csv|--json]' \
                'Rebuild from seeds in a new directory. Pin to first allowed CPU if possible.' \
                'Cold bootstrap: one run (Linux uptime, 10 ms resolution), both fixed points.' \
                'Self-compile: median of N runs per mode (default 3), monotonic wall clock.' \
                '--native: also run 8 checksum-checked workloads (warmup + 5 samples; 800 MB).'
            exit 0 ;;
        *) die "unknown option: $1 (try --help)" ;;
    esac
    [ "$#" -gt 0 ] || die 'missing option value'
    shift
done
case $samples in ''|0*|*[!0-9]*|???*) die 'expected 1..99 self-compile samples' ;; esac
case $cpu in
    auto)
        cpu=unpinned
        if command -v taskset >/dev/null 2>&1; then
            first=$(awk '/^Cpus_allowed_list:/ {sub(/[-,].*/, "", $2); print $2}' /proc/self/status)
            if taskset -pc "$first" $$ >/dev/null 2>&1; then cpu=$first; fi
        fi ;;
    ''|0?*|*[!0-9]*) die 'expected a CPU number' ;;
    *) taskset -pc "$cpu" $$ >/dev/null || die "cannot pin CPU $cpu" ;;
esac

mkdir -p build
tmp=$(mktemp -d build/score.XXXXXXXX)
trap 'rm -rf "$tmp"' 0
trap 'exit 1' HUP INT TERM

# No prior executable is required or consulted. As in test.sh, keep 08
# and 09 fractional uptime fields from being interpreted as octal.
uptime_ms() {
    IFS=' .' read -r sec frac rest </proc/uptime
    printf '%s\n' "$((sec * 1000 + (1$frac - 100) * 10))"
}
start=$(uptime_ms)
./bootstrap.sh "$tmp" >&2
end=$(uptime_ms)
[ "$end" -gt "$start" ] || die 'invalid bootstrap interval'
"$tmp/blade_rel" --mode=release bench/blade/timer.blade bench/blade/lib/timing.blade -o "$tmp/timer"

# Median wall time including process startup and output. Compare every
# image against the same-mode compiler, outside the measured interval.
self_compile() {
    i=0
    : >"$tmp/ns"
    while [ "$i" -lt "$samples" ]; do
        t0=$("$tmp/timer")
        "$tmp/$2" --mode="$1" src/*.blade -o "$tmp/output-$1-$i"
        t1=$("$tmp/timer")
        cmp "$tmp/$2" "$tmp/output-$1-$i" >&2
        [ "$t1" -gt "$t0" ] || die 'invalid self-compile interval'
        printf '%s\n' "$((t1 - t0))" >>"$tmp/ns"
        i=$((i+1))
    done
    awk -v mode="$1" '{
        for (j=NR; j>1 && t[j-1]>$1; --j) t[j]=t[j-1]
        t[j]=$1+0
    } END {
        median=(t[int((NR+1)/2)]+t[int((NR+2)/2)])/2000000
        printf "self_compile %s - %.6f - %d\n", mode, median, NR
    }' "$tmp/ns" >>"$tmp/rows"
}

# Collect first, so a bad image, nonzero benchmark exit or truncated
# native report cannot leave a plausible-looking partial CSV/JSON file.
printf 'bootstrap cold - %s - 1\n' "$((end - start))" >"$tmp/rows"
for stage in hex0 asm0 lisp0 blade0 blade1 blade_rel; do
    size=$(wc -c <"$tmp/$stage")
    [ "$size" -gt 0 ] || die "empty stage $stage"
    printf 'stage %s %s - - -\n' "$stage" "$size" >>"$tmp/rows"
done
self_compile dev blade1
self_compile release blade_rel
if [ "$native" = yes ]; then
    # Auto inherits our single-CPU affinity when pinned.
    CPU=auto TRIALS=1 BLADE_REL="$tmp/blade_rel" bench/run_native.sh >"$tmp/native"
    exec 3<"$tmp/native"
    read -r label actual rest <&3
    [ "$label $actual" = "CPU: $cpu" ] || die 'native CPU mismatch'
    read -r header <&3
    [ "$header" ] || die 'missing native column names'
    passed=0
    while read -r expected sum; do
        read -r name size ms hash extra <&3 || die "missing $expected"
        [ "$name:$hash:$extra" = "$expected:$sum:" ] || die "invalid result for $expected"
        printf 'native %s %s %s %s 5\n' "$name" "$size" "$ms" "$hash" >>"$tmp/rows"
        passed=$((passed+1))
    done <bench/blade/checksums.txt
    read -r summary <&3
    [ "$passed:$summary" = '8:8/8 checksums verified' ] || die 'incomplete native suite'
    exec 3<&-
fi

awk -v fmt="$format" -v cpu="$cpu" -v native="$native" '
    function number(v) { return v=="-" ? "null" : v }
    BEGIN {
        row="%-13s %-14s %9s %14s %16s %7s\n"
        if (fmt=="csv") print "section,name,bytes,ms,checksum,samples,cpu"
        else if (fmt=="json") printf "["
        else {
            print "Blade scoreboard  CPU: " cpu "  Dev/Release fixed points: exact"
            printf row, "section", "name", "bytes", "ms", "checksum", "samples"
        }
    }
    {
        if (fmt=="csv") {
            for (i=3; i<=6; i++) if ($i=="-") $i=""
            printf "%s,%s,%s,%s,%s,%s,%s\n",$1,$2,$3,$4,$5,$6,cpu
        } else if (fmt=="json") {
            if (NR>1) printf ","
            printf "\n  {\"section\":\"%s\",\"name\":\"%s\",\"bytes\":%s,\"ms\":%s,",$1,$2,number($3),number($4)
            printf "\"checksum\":%s,\"samples\":%s,\"cpu\":\"%s\"}",($5=="-" ? "null" : "\"" $5 "\""),number($6),cpu
        } else printf row, $1,$2,$3,$4,$5,$6
    }
    END {
        if (fmt=="json") print "\n]"
        if (fmt=="table" && native=="yes") print "8/8 checksums verified"
    }' "$tmp/rows"
