#!/bin/sh
# Use system libz only in the test harness, not in the Blade executable.
set -efu
case $0 in */*) base=${0%/*} ;; *) base=. ;; esac
. "$base/../../test/blade/check_common.sh"
check_root
[ "$#" -le 1 ] || { echo "usage: $0 [BUILD]" >&2; exit 1; }
bin=${1:-build}
case $bin in -*) bin=./$bin ;; esac
[ -d build ] || mkdir -p build
check_workspace build/zlib.XXXXXXXX
umask 077
set -- examples/zlib/spec_ref.blade examples/zlib/simple_codec.blade \
    examples/zlib/fast_codec.blade examples/zlib/main.blade
"$bin/blade" test --nonfunc "$@" -o "$d/raw"
"$bin/blade" verify "$d/raw"
"$bin/blade" cost "$@" > "$d/cost"
"${CC:-cc}" -O3 bench/ref_c/zlib_ref.c -lz -o "$d/zlib_ref"
"$d/zlib_ref" --dump "$d" > "$d/reference.json"
python3 examples/zlib/check.py "$d"
