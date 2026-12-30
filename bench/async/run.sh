#!/bin/sh
set -eu
case $0 in */*) here=${0%/*} ;; *) here=. ;; esac
. "$here/../metrics.sh"
. "$here/../../test/blade/check_common.sh"
check_root

tool=async cpu=${CPU:-auto} trials=7
usage() {
    echo 'Usage: bench/async/run.sh [--check | --trials N]'
    echo 'Check both workloads once, or run 1..101 trials (default 7) after warmup.'
    echo 'First check 259 schedules and replay the two-event shared-frame witness.'
    echo 'Timings include setup and checksum, not output. CPU defaults to auto.'
    echo 'One pipeline op resumes one of 128 tasks. One echo op round-trips'
    echo 'a 16-byte frame over one of 32 nonblocking Unix socketpairs.'
    echo 'Code bytes: Blade code with inline data, GCC executable LOAD segment'
    echo '(excluding shared libraries). Requires Linux, gcc and GNU binutils.'
}
case $#:${1:-} in
    0:) ;;
    1:--check) trials=0 ;;
    1:--help|1:-h) usage; exit 0 ;;
    2:--trials)
        case $2 in
            [1-9]|[1-9][0-9]|100|101) trials=$2 ;;
            *) die 'expected 1..101 trials' ;;
        esac ;;
    *) usage >&2; exit 2 ;;
esac

src=bench/async
cc=build/blade
[ -x "$cc" ] || ./bootstrap.sh build
check_workspace 'build/async.XXXXXXXX'

# Each engine implements AsyncTasks; use the same scheduler and I/O driver.
# Driver functions depending on the frame layout infer exact bounds per build.
build_engine() {
    output=$d/$2
    set -- --std "$src/$engine.blade" "$src/$1.blade"
    "$cc" build --nonfunc "$@" -o "$output"
    "$cc" verify "$output"
    "$cc" cost "$@" >"$d/cost"
    grep -Eq '^\(cost Async(Bench|Dst)\.main .*\(heap \(bound (0|inferred)\) \(charged 0\) \(inferred 0\)' "$d/cost" ||
        die "$engine: expected zero heap"
    if grep -Eq '^\(cost Async(Tasks|Bench|Dst)\..*\(spare [1-9]' "$d/cost"; then
        die "$engine: expected exact bounds"
    fi
}
engines=manual
for engine in $engines; do
    build_engine dst "$engine-dst"
    "$d/$engine-dst" >"$d/dst"
    build_engine driver "$engine"
done
gcc -std=c11 -O3 -Wall -Wextra -Werror -pedantic "$src/reference.c" -o "$d/gcc"
if [ "$trials" -gt 0 ]; then
    "$cc" build --nonfunc --std bench/elf_profile.blade -o "$d/profile"
    "$cc" verify "$d/profile"
    "$cc" build --nonfunc --std bench/metrics.blade -o "$d/metrics"
    "$cc" verify "$d/metrics"
    pin_cpu
fi

# Check against fixed oracles on every pass, not just agreement between rows.
set -- gcc $engines
trial=0
while [ "$trial" -le "$trials" ]; do
    for row do
        "$d/$row" >"$d/out" || die "$row failed"
        { read -r requests a replies b rest && ! read -r extra; } <"$d/out" ||
            die "$row expected one result"
        [ "$requests" = a6c51284169f53a7 ] || die "$row pipeline: got $requests"
        [ "$replies" = f07c3834db725841 ] || die "$row echo: got $replies"
        [ -z "$rest" ] && [ "$a" -gt 0 ] && [ "$b" -gt 0 ] || die "$row invalid timings"
        if [ "$trial" -gt 0 ]; then
            echo "$a" >>"$d/$row.pipeline"
            echo "$b" >>"$d/$row.echo"
        fi
    done
    # Rotate the first runner to distribute order effects across trials.
    set -- "$@" "$1"; shift
    trial=$((trial + 1))
done
cat "$d/dst" >"$d/result"
echo "checksums pipeline=0x$requests echo=0x$replies ($engines gcc)" >>"$d/result"
if [ "$trials" -eq 0 ]; then cat "$d/result"; exit 0; fi

median_ns() {
    units=$1
    set --
    while read -r sample; do set -- "$@" "$sample"; done
    [ "$#" -eq "$trials" ] || die 'missing sample'
    ns=$("$d/metrics" median "$@") || exit 1
    "$d/metrics" ratio3 "$ns" "$units"
}

readelf -lW "$d/gcc" >"$d/headers"
bytes=0
while read -r type offset va pa size mem flags; do
    case $type:$flags in 'LOAD:R E '*) bytes=$((bytes + size)) ;; esac
done <"$d/headers"
[ "$bytes" -gt 0 ] || die 'no GCC executable segment'
echo "cpu=$cpu trials=$trials pipeline_resumes=8388608 echo_roundtrips=32768" >>"$d/result"
for row in gcc $engines; do
    if [ "$row" != gcc ]; then
        "$d/profile" "$d/$row" >"$d/info"
        read -r total code rest <"$d/info"
        bytes=${code#code_bytes=}
    fi
    a=$(median_ns 8388608 <"$d/$row.pipeline")
    b=$(median_ns 32768 <"$d/$row.echo")
    echo "$row code_bytes=$bytes pipeline_median_ns/op=$a echo_median_ns/op=$b" >>"$d/result"
done
cat "$d/result"
