#!/bin/sh
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) . "${0%/*}/metrics.sh" ;; *) . ./metrics.sh ;; esac
bench_root
mode=print
case ${1:-} in
    --check) mode=check; shift ;;
    -h|--help) cat bench/report.help; exit 0 ;;
esac
[ "$#" -le 1 ] || exit 1
bin=${1:-build}
case $bin in -*) echo 'Try bench/check_report.sh --help' >&2; exit 1 ;; esac
if [ ! -x "$bin/blade_rel" ]; then ./bootstrap.sh "$bin"; fi
workspace "$bin" report
build_control "$bin/blade_rel" "$tmp/control" bench/report_driver.blade
"$tmp/control" "$bin" "$tmp" "$mode"
