#!/bin/sh
# Native Linux/x86-64. Run CPU=2 test/blade/dst.sh to choose a logical CPU.
# Inspect a replay: build/dst-release replay 32 | od -An -v -w80 -tu8
# Use shrink instead of replay for the minimized witness (exit 3 if none).
set -eu
case $0 in */*) . "${0%/*}/check_common.sh" ;; *) . ./check_common.sh ;; esac
check_root
case $#:${1:-} in
    0:) ./test.sh --dst ;;
    1:--check) exec ./test.sh --dst ;;
    *) echo 'usage: dst.sh [--check]' >&2; exit 1 ;;
esac
. ./bench/metrics.sh
tool=dst cpu=${CPU:-auto}
prepare_benchmark dst-bench
build_control build/blade_rel "$d/bench" bench/blade/lib/timing.blade bench/dst_driver.blade
"$d/bench" "$d" "$cpu"
