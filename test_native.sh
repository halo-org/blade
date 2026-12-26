#!/bin/sh
# After ./bootstrap.sh. No C compiler, interpreter or build system required.
set -eu
export LC_ALL=C
case $0 in */*) cd "${0%/*}" ;; esac
boot=${1:-build/bootstrap}
test -x "$boot/blade_rel" && test -x "$boot/blade1" || {
    printf '%s\n' 'run ./bootstrap.sh first' >&2
    exit 1
}
mkdir -p build
d=$(mktemp -d build/native.XXXXXXXX)
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM

# Preserve the audited library implementations. Only expand constructs not
# yet accepted by Direct (payload enums, array initializers, assert, add32).
"$boot/blade_rel" --mode=release src/lex.blade src/parse.blade \
    test/blade/lower_std.blade -o "$d/lower"
for module in linux ct sha256 slab ring sort; do
    "$d/lower" < "src/std/$module.blade" > "$d/$module.blade"
done

expect() {
    expected=$1; shift
    status=0
    "$@" || status=$?
    if [ "$status" -ne "$expected" ]; then
        printf 'expected exit %d, got %d: %s\n' "$expected" "$status" "$*" >&2
        exit 1
    fi
    controls=$((controls + 1))
}

program() {
    printf '(module %s (export main) (import) (fn main (params) u64 (uses) (bounds (stack 64) (heap 0) (steps 64)) (body (return %s))))\n' "$1" "$2" > "$d/input"
}

reject() {
    if [ "$#" -eq 2 ]; then program Bad "$2"; fi
    expect "$1" "$compiler" "$mode" "$d/input" "$d/rejected" "$d/bad.btv"
    test ! -f "$d/rejected"
    test ! -f "$d/bad.btv"
}

printf Blade > "$d/expected"
controls=0
total=0
for mode in dev release; do
    case $mode in dev) compiler=$boot/blade1 ;; release) compiler=$boot/blade_rel ;; esac
    "$compiler" --mode="$mode" "$d"/*.blade test/blade/ops.blade \
        test/blade/support.blade test/blade/std.blade -o "$d/std"
    std=$("$d/std" "$d/roundtrip")
    cmp "$d/expected" "$d/roundtrip"
    "$compiler" --mode="$mode" src/lex.blade src/parse.blade src/fmt.blade \
        src/check.blade src/mir.blade src/vcgen.blade src/kernel.blade \
        src/solver.blade src/opt.blade src/x64.blade src/elf64.blade src/tval.blade \
        test/blade/support.blade test/blade/compiler.blade -o "$d/pipeline"
    pipeline=$("$d/pipeline" < test/blade/compiler.blade)
    test "$std" -gt 0 && test "$pipeline" -gt 0 || exit 1
    printf '%s: std=%d pipeline=%d\n' "$mode" "$std" "$pipeline"
    total=$((total + std + pipeline))

    printf '(module Broken' > "$d/input"
    reject 3
    reject 4 missing
    reject 6 '(/ 3 0)'
    reject 6 '(+ 18446744073709551615 1)'
    program Linux '(syscall1 257 0)'
    expect 46 "$compiler" --mode="$mode" "$d/input" -o "$d/rejected" 2>"$d/error"
    test ! -f "$d/rejected"
    program Good '(+ 3 6)'
    "$compiler" "$mode" "$d/input" "$d/good" "$d/good.btv"
    test -s "$d/good.btv"
    expect 9 "$d/good"
done
printf 'native checks=%d controls=%d\n' "$total" "$controls"
