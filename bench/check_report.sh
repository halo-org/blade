#!/bin/sh
set -eu
case $0 in */*) . "${0%/*}/metrics.sh" ;; *) . ./metrics.sh ;; esac
bench_root
mode=print
case ${1:-} in
    --check) mode=check; shift ;;
    -h|--help) help_only report "$#" ;;
esac
[ "$#" -le 1 ] || help_page report 1 >&2
bin=${1-build}
case $bin in ''|-*|*' '*|*@*) help_page report 1 >&2 ;; esac
tool=check_report
if [ -e "$bin" ] && [ ! -d "$bin" ]; then die "Not a directory: $bin"; fi
if [ ! -e "$bin/blade_rel" ] && [ ! -L "$bin/blade_rel" ]; then ./bootstrap.sh "$bin"; fi
for cc in "$bin/blade_rel" "$bin/blade1"; do
    [ -f "$cc" ] && [ -s "$cc" ] && [ -x "$cc" ] || die "Not a compiler: $cc"
done
check_workspace "$bin/report.XXXXXXXX"
build_control "$bin/blade_rel" "$d/control" bench/report_driver.blade
"$d/control" "$bin" "$d" "$mode"
