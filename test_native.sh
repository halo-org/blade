#!/bin/sh
# After ./bootstrap.sh. No C compiler, interpreter or build system required.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}" ;; esac
. ./test/blade/check_common.sh
boot=${1:-build/bootstrap}
test -x "$boot/blade_rel" && test -x "$boot/blade1" || {
    printf '%s\n' 'run ./bootstrap.sh first' >&2
    exit 1
}
mkdir -p build
check_workspace build/native.XXXXXXXX

expect() { expect_status "$@"; controls=$((controls+1)); }

program() {
    printf '(module %s (export main) (import) (fn main (params) u64 (uses) (bounds (stack 64) (heap 0) (steps 64)) (body (return %s))))\n' "$1" "$2" > "$d/input"
}

reject() {
    if [ "$#" -eq 2 ]; then program Bad "$2"; fi
    expect "$1" "$compiler" "$action" --certificate="$d/bad.btv" "$d/input" -o "$d/rejected"
    no_output "$d/rejected"
    no_output "$d/bad.btv"
}

set -- src/std/system/linux.blade src/std/core/ct.blade src/std/crypto/sha256.blade src/std/collections/slab.blade \
    src/std/collections/ring.blade src/std/collections/sort.blade test/blade/support.blade test/blade/stdlib/std.blade
printf Blade > "$d/expected"
fresh_build "$d/std" "$boot/blade_rel" build "$@"
checked=$("$d/std" "$d/build.roundtrip")
cmp "$d/expected" "$d/build.roundtrip"
controls=0
total=0
for mode in dev release; do
    case $mode in dev) compiler=$boot/blade1; action=--internal-dev ;; release) compiler=$boot/blade_rel; action=build ;; esac
    fresh_build "$d/std" "$compiler" --internal-"$mode" "$@"
    std=$("$d/std" "$d/$mode.roundtrip")
    test "$std" = "$checked"
    cmp "$d/expected" "$d/$mode.roundtrip"
    fresh_build "$d/pipeline" "$compiler" --internal-"$mode" src/lex.blade src/parse.blade src/fmt.blade \
        src/check.blade src/mir.blade src/vcgen.blade src/kernel.blade \
        src/solver.blade src/opt.blade src/x64.blade src/elf64.blade src/tval.blade \
        test/blade/support.blade test/blade/compiler/pipeline.blade
    pipeline=$("$d/pipeline" < test/blade/compiler/pipeline.blade)
    test "$std" -gt 0 && test "$pipeline" -gt 0 || exit 1
    printf '%s: std=%d pipeline=%d\n' "$mode" "$std" "$pipeline"
    total=$((total + std + pipeline))

    printf '(module Broken' > "$d/input"
    reject 3
    reject 4 missing
    reject 6 '(/ 3 0)'
    reject 6 '(+ 18446744073709551615 1)'
    program Linux '(syscall1 257 0)'
    expect 46 "$compiler" --internal-"$mode" "$d/input" -o "$d/rejected" 2>"$d/error"
    no_output "$d/rejected"
    program Good '(+ 3 6)'
    "$compiler" "$action" --certificate="$d/$mode.btv" "$d/input" -o "$d/$mode"
    test -s "$d/$mode.btv"
    expect 9 "$d/$mode"
done
printf 'native checks=%d controls=%d\n' "$total" "$controls"
