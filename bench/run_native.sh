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
previous=
for option do
    if [ "$previous" = --cpu ]; then cpu=$option; fi
    case $option in -h|--help) cat bench/native.help; exit 0 ;; esac
    previous=$option
done
[ -x "$compiler" ] || die 'run ./bootstrap.sh build first'
pin_cpu
mkdir -p build
workspace build bench
build_control "$compiler" "$tmp/native" bench/score_native.blade bench/native_driver.blade
"$tmp/native" "$compiler" "$tmp" "$cpu" "$(command -v gcc || :)" "$PATH" "$trials" "$@"
