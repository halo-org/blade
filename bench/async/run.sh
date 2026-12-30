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
    echo 'Check full task lifetimes, 259 schedules and a two-event bug replay.'
    echo 'Timings include setup and checksum, not output. CPU defaults to auto.'
    echo 'One pipeline op resumes one of 128 tasks. One echo op round-trips'
    echo 'a 16-byte frame over one of 32 nonblocking Unix socketpairs.'
    echo 'Compare GCC, a manual state machine and compiler-generated effects.'
    echo 'The io_uring row batches 32 echoes using the manual state machine.'
    echo 'Blade step charges bound complete loops even when a handler escapes.'
    echo 'The verified ring model always runs. A denied or unavailable setup'
    echo 'skips only the live row. Setup maps two 4 KiB shared ring pages.'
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
    entry=$src/$1.blade
    shift 2
    set -- --std "$src/$engine.blade" "$@" "$entry"
    "$cc" build --nonfunc "$@" -o "$output"
    "$cc" verify "$output"
    "$cc" cost "$@" >"$d/cost"
    grep -Eq '^\(cost Async(Bench|Dst|Model)\.main .*\(heap \(bound (0|inferred)\) \(charged 0\) \(inferred 0\)' "$d/cost" ||
        die "$engine: expected zero heap"
    if grep -Eq '^\(cost Async(Tasks|Bench|Dst|Model|Ring)\..*\(spare [1-9]' "$d/cost"; then
        die "$engine: expected exact bounds"
    fi
}

# Generated handler operations inherit their enclosing stack cap. Infer the
# two resume functions instead and check their exact costs here, so that the
# spare-budget check above still covers every declared bound.
check_resume() {
    cost=$(grep -F "(cost AsyncTasks.resume-$1 " "$d/cost") || die "missing $1 cost"
    case $cost in
        *"(peak $2)"*"(charged 0) (inferred 0)"*"(charged $3) (inferred $3)"*) ;;
        *) die "$engine $1: unexpected cost: $cost" ;;
    esac
    echo "$engine resume-$1 stack=$2 heap=0 steps=$3" >>"$d/budgets"
}

# Every 128 turns each slot advances 64 times: 65536 resumes per task,
# or 21845 lookup/publish/send triples and one final lookup. The echo
# task likewise returns its last reply after 1023 receive/send pairs.
engines='manual effects'
echo 'dst schedules=259 checksum=0x63ad2121b1a227f9 shared-frame seed=1 events=320->2 replay=5,9' >"$d/expected"
for engine in $engines; do
    build_engine dst "$engine-dst"
    "$d/$engine-dst" >"$d/dst"
    cmp "$d/dst" "$d/expected" || die "$engine: schedule or replay mismatch"
    build_engine driver "$engine"
    case $engine in
        manual) check_resume request 32 49; check_resume echo 24 26 ;;
        effects) check_resume request 120 961318; check_resume echo 120 36959 ;;
    esac
done

# Syscall 425 is outside the resource checker's syscall set. Check the same
# driver with reverse-order in-memory completions, including all wraparounds.
# Only the live entry point needs build --invariants instead of --nonfunc.
engine=manual
build_engine model model "$src/ring.blade"
"$d/model"
grep -Eq '^\(cost AsyncRing\.run .*\(heap \(bound 0\) \(charged 0\) \(inferred 0\)' "$d/cost" ||
    die 'expected zero heap in the ring loop'
"$cc" build --invariants --std "$src/manual.blade" "$src/ring.blade" "$src/uring.blade" -o "$d/uring"
"$cc" verify "$d/uring"

gcc -std=c11 -O3 -Wall -Wextra -Werror -pedantic "$src/reference.c" -o "$d/gcc"
if [ "$trials" -gt 0 ]; then
    "$cc" build --nonfunc --std bench/elf_profile.blade -o "$d/profile"
    "$cc" verify "$d/profile"
    "$cc" build --nonfunc --std bench/metrics.blade -o "$d/metrics"
    "$cc" verify "$d/metrics"
    pin_cpu
fi

# Check against fixed oracles on every pass, not just agreement between rows.
rows="gcc $engines uring"
set -- $rows
pipeline_hash=a6c51284169f53a7 echo_hash=f07c3834db725841
ring=live
trial=0
while [ "$trial" -le "$trials" ]; do
    for row do
        if [ "$row" = uring ] && [ "$ring" = unavailable ]; then continue; fi
        "$d/$row" >"$d/out" || die "$row failed"
        { read -r requests a replies b rest && ! read -r extra; } <"$d/out" ||
            die "$row expected one result"
        if [ "$row" = uring ]; then
            [ -z "$replies$b$rest" ] || die 'unexpected ring output'
            if [ "$requests" = unavailable ] && [ -z "$a" ] && [ "$trial" -eq 0 ]; then
                ring=unavailable
                continue
            fi
            replies=$requests b=$a
        else
            [ "$requests" = "$pipeline_hash" ] || die "$row pipeline: got $requests"
            [ "$a" -gt 0 ] || die "$row invalid pipeline interval"
            if [ "$trial" -gt 0 ]; then echo "$a" >>"$d/$row.pipeline"; fi
        fi
        [ "$replies" = "$echo_hash" ] || die "$row echo: got $replies"
        [ -z "$rest" ] && [ "$b" -gt 0 ] || die "$row invalid echo interval"
        if [ "$trial" -gt 0 ]; then echo "$b" >>"$d/$row.echo"; fi
    done
    # Rotate the first runner to distribute order effects across trials.
    set -- "$@" "$1"; shift
    trial=$((trial + 1))
done
cat "$d/dst" "$d/budgets" >"$d/result"
echo "checksums pipeline=0x$pipeline_hash echo=0x$echo_hash ($engines gcc)" >>"$d/result"
echo "ring_model=passed io_uring=$ring" >>"$d/result"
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
for row in $rows; do
    if [ "$row" = uring ] && [ "$ring" = unavailable ]; then continue; fi
    if [ "$row" != gcc ]; then
        "$d/profile" "$d/$row" >"$d/info"
        read -r total code rest <"$d/info"
        bytes=${code#code_bytes=}
    fi
    a=-
    if [ "$row" != uring ]; then a=$(median_ns 8388608 <"$d/$row.pipeline"); fi
    b=$(median_ns 32768 <"$d/$row.echo")
    echo "$row code_bytes=$bytes pipeline_median_ns/op=$a echo_median_ns/op=$b" >>"$d/result"
done
cat "$d/result"
