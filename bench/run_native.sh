#!/bin/sh
# From any directory, after ./bootstrap.sh build or with BLADE_REL set.
set -eu
case $0 in */*) . "${0%/*}/metrics.sh" ;; *) . ./metrics.sh ;; esac
bench_options run_native "$@"
compiler=${BLADE_REL:-build/blade_rel}
[ -f "$compiler" ] && [ -x "$compiler" ] || die 'run ./bootstrap.sh build first'
prepare_benchmark bench
build_control "$compiler" "$d/native" bench/score_native.blade bench/native_driver.blade
"$d/native" "$compiler" "$d" "$cpu" "$(command -v gcc || :)" "$PATH" "${TRIALS:-1}" "$@"
