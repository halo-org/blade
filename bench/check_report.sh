#!/bin/sh
set -eu
case $0 in */*) . "${0%/*}/metrics.sh" ;; *) . ./metrics.sh ;; esac
bench_root
mode=print
case ${1:-} in
    --check) mode=check; shift ;;
    -h|--help) help_page report ;;
esac
[ "$#" -le 1 ] || help_page report 1 >&2
bin=${1:-build}
case $bin in -*) help_page report 1 >&2 ;; esac
[ ! -d "$bin/blade_rel" ] || { echo "Not a compiler: $bin/blade_rel" >&2; exit 1; }
if [ ! -x "$bin/blade_rel" ]; then ./bootstrap.sh "$bin"; fi
check_workspace "$bin/report.XXXXXXXX"
build_control "$bin/blade_rel" "$d/control" bench/report_driver.blade
"$d/control" "$bin" "$d" "$mode"
