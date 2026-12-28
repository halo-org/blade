#!/bin/sh
# After ./bootstrap.sh build. Emit and inspect the guest, never execute it on the host.
set -efu
case $0 in */*) base=${0%/*} ;; *) base=. ;; esac
. "$base/../../test/blade/check_common.sh"
check_root
[ "$#" -le 1 ] || { echo "usage: $0 [BUILD]" >&2; exit 1; }
bin=${1:-build}
case $bin in -*) bin=./$bin ;; esac
[ -d build ] || mkdir -p build
check_workspace build/entry.XXXXXXXX
run_entry metal
