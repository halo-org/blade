#!/bin/sh
set -eu
case $0 in */*) . "${0%/*}/metrics.sh" ;; *) . ./metrics.sh ;; esac
bench_root
mode=print
case ${1:-} in
    --check) mode=check; shift ;;
    -h|--help) help_page report ;;
esac
[ "$#" -le 1 ] || exit 1
bin=${1:-build}
case $bin in -*) echo 'Try bench/check_report.sh --help' >&2; exit 1 ;; esac
if [ ! -x "$bin/blade_rel" ]; then ./bootstrap.sh "$bin"; fi
check_workspace "$bin/report.XXXXXXXX"
build_control "$bin/blade_rel" "$d/control" bench/report_driver.blade
"$d/control" "$bin" "$d" "$mode"
