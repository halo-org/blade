#!/bin/sh
set -eu
cd "$(dirname "$0")"
export LC_ALL=C
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
# Example: CC=gcc CFLAGS='-O1 -fsanitize=address,undefined' ./check.sh
build() {
    "$CC" -std=c11 -Wall -Wextra -Werror $CFLAGS "$@" -o "$tmp/check"
}
CC=${CC:-cc}
CFLAGS=${CFLAGS:--O2}
for test in tests/*.c; do
    source=${test#tests/}
    build "$test"
    "$tmp/check"
    build main.c "$source"
    printf '%s: ' "$source"
    "$tmp/check"
done
