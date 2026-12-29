#!/bin/sh
set -eu
[ "$#" = 4 ] || { echo "usage: $0 BUILD HTMLGEN TEMPLATE CALLER" >&2; exit 9; }
case $0 in */*) root=${0%/*}/../../.. ;; *) root=../../.. ;; esac
. "$root/test/blade/check_common.sh"
case $2 in */*) gen=$2 ;; *) gen=$(command -v "$2") || gen= ;; esac
if [ ! -f "$gen" ] || [ ! -x "$gen" ]; then
    echo "cannot run template generator: $2" >&2
    exit 9
fi
run_integration "$1/blade_rel" stage "$1" "$gen" "$3" "$4"
