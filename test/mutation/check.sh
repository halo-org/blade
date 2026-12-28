#!/bin/sh
# Exercise every site against the same checked build and test as its original.
set -eu
case $0 in */*) . "${0%/*}/../blade/check_common.sh" ;; *) . ../blade/check_common.sh ;; esac
check_root
[ -d build ] || mkdir -p build
check_workspace build/entry.XXXXXXXX
bin=${1:-$d/build}
if [ "$#" = 0 ]; then ./bootstrap.sh "$bin"; fi
run_entry mutations
