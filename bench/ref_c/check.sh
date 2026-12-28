#!/bin/sh
set -eu
case $0 in */*) here=${0%/*} ;; *) here=. ;; esac
. "$here/../../test/blade/check_common.sh"
check_root
src=bench/ref_c
case ${SANITIZE:-both} in
    both|0|1) ;;
    *) echo 'expected SANITIZE=0 or 1' >&2; exit 2 ;;
esac
workloads='quicksort sha256 byte_scan sexpr_parse btree_ops simd_dot sat_tiny mini_compile'
if [ ! -x build/blade_rel ] || [ ! -x build/blade1 ]; then ./bootstrap.sh build; fi
check_workspace 'build/ref_c.XXXXXXXX'

native() {
    build/blade_rel build bench/blade/lib/*.blade "bench/blade/$name.blade" "$@" -o "$d/native"
    build/blade1 verify "$d/native"
    build/blade_rel verify "$d/native"
}

# Use the actual timing drivers in single-pass mode. Neither a matching
# pair of stale checksums nor a missing workload is a passing result.
for name in $workloads; do
    native "bench/blade/native/$name.blade"
    sum=$("$d/native" --check)
    printf '%s %s\n' "$name" "$sum" >>"$d/checksums"
    printf 'ok %s\n' "$sum" >"$d/$name.expected"
    native "$src/tests/io.blade" "$src/tests/$name.blade"
    mv "$d/native" "$d/$name.native"
done
cmp bench/blade/checksums.txt "$d/checksums"

build() {
    "$compiler" -std=c11 -pedantic -O3 -Wall -Wextra -Werror ${CFLAGS-} "$@" -o "$d/check"
}

matrix_row() {
    printf '%s -O3 %s\n' "$compiler" "$*"
    # Some Linux distributions ship Clang without compiler-rt. Probe the
    # link first and use the system sanitizer libraries if necessary.
    if "$compiler" --version | grep -qi clang &&
       ! printf '%s\n' 'int main(void) { return 0; }' |
           build "$@" -x c - 2>/dev/null; then
        set -- "$@" -fno-sanitize-link-runtime -lasan -lubsan
    fi
    build "$@" "$src/compile.c"
    for name in $workloads; do
        printf '  %s: ' "$name"
        build "$@" "$src/tests/$name.c"
        "$d/check" "$d/input" >"$d/result"
        test -s "$d/input"
        test -s "$d/result"
        # Run the native driver once. Require byte-identical fixtures from
        # every later C build before reusing its native result.
        if [ -f "$d/$name.in" ]; then
            cmp "$d/$name.in" "$d/input"
        else
            mv "$d/input" "$d/$name.in"
            "$d/$name.native" <"$d/$name.in" >"$d/$name.out"
        fi
        cmp "$d/$name.out" "$d/result"
        build "$@" "$src/main.c" "$src/$name.c"
        "$d/check" >"$d/sum"
        cmp "$d/$name.expected" "$d/sum"
        cat "$d/sum"
        if [ "$name" = mini_compile ]; then
            # Exercise the scoreboard calling convention, including the
            # literal zero that means it did not measure compile time.
            row=$("$d/check" "$name" gcc-O3 0 --csv)
            case $row in
                "$name",gcc-O3,*,0) ;;
                *) echo "invalid scoreboard row: $row" >&2; exit 1 ;;
            esac
        fi
    done
}

# Default to the complete matrix. For a targeted run, for example:
# CC=clang SANITIZE=1 bench/ref_c/check.sh
matrix() {
    compiler=$1
    if [ "${SANITIZE:-both}" != 1 ]; then matrix_row; fi
    if [ "${SANITIZE:-both}" != 0 ]; then
        matrix_row -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
    fi
}
if [ -n "${CC-}" ]; then
    matrix "$CC"
else
    matrix gcc
    matrix clang
fi
