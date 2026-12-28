#!/bin/sh
set -eu
case $0 in */*) root=${0%/*}/../../.. ;; *) root=../../.. ;; esac
. "$root/test/blade/check_common.sh"
case ${1:-}:$# in
    wasm32:[12]|arm64:[12]|linux:[12]) cc=${2:-$root/build/blade_rel} ;;
    *) echo "usage: $0 wasm32|arm64|linux [BLADE]" >&2; exit 1 ;;
esac
case $cc in */*) ;; *) cc=$(command -v "$cc") ;; esac
run_integration "$cc" project "$1"
