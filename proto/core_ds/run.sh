#!/bin/sh
set -eu
cd "$(dirname "$0")"
export LC_ALL=C
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
CC=${CC:-cc}
CFLAGS=${CFLAGS:--O3}
build() {
    "$CC" -std=c11 -Wall -Wextra -Wpedantic -Werror $CFLAGS core.c "$1.c" -o "$tmp/$1"
}
build test
build bench
echo 'metric,value,unit'
lines=$(cat core.h core.c test.c bench.c run.sh | wc -l)
echo "total_loc,$lines,lines"
"$tmp/test"
"$tmp/bench"
