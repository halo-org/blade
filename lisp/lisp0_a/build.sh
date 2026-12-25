#!/bin/sh
set -eu
src=$(dirname "$0")
if [ "$#" -eq 0 ]; then
    mkdir -p "$src/../../build"
    set -- "$src/../../build/lisp0_a"
fi
out=$1
obj=$(mktemp)
trap 'rm -f "$obj"' EXIT
if [ "$#" -eq 2 ]; then
    as --64 --defsym "HEAP_KB=$2" -o "$obj" "$src/runtime.s"
else
    as --64 -o "$obj" "$src/runtime.s"
fi
ld -s -static -z noexecstack -z noseparate-code -z nosectionheader -o "$out" "$obj"
