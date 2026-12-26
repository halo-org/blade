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

# Preserve the audited library implementations. Only expand constructs not
# yet accepted by Direct (payload enums, array initializers, assert, add32).
"$boot/blade_rel" --mode=release src/lex.blade src/parse.blade \
    test/blade/lower_std.blade -o "$d/lower"
for module in linux ct sha256 slab ring sort; do
    "$d/lower" < "src/std/$module.blade" > "$d/$module.blade"
done

# Keep the historical all-lowered program as an explicit gap. Its
# ordinary arithmetic helpers cannot be called from a CT function.
bin=$boot
fresh_build "$d/legacy" "$boot/blade1" --mode=dev "$d"/*.blade \
    test/blade/ops.blade test/blade/support.blade test/blade/std.blade
verify_both 8 "$d/legacy"
reject_release "$boot/blade_rel" "$d/denied" "$d"/*.blade \
    test/blade/ops.blade test/blade/support.blade test/blade/std.blade
legacy=$("$d/legacy" "$d/legacy.roundtrip")

# Use the real CT modules in the positive image. Replacing SysResult
# with a struct increases the decode frame and each caller by 24 bytes.
"$boot/blade_rel" fmt "$d/linux.blade" >"$d/source"
changed=0
while IFS= read -r line; do
    case $line in
        '    (bounds (stack 24)'*) ;;
        '    (bounds (stack '*)
            tail=${line#*'(stack '}
            bound=${tail%%')'*}
            line="${line%"$tail"}$((bound+24))${tail#"$bound"}"
            changed=$((changed+1)) ;;
    esac
    printf '%s\n' "$line"
done <"$d/source" >"$d/linux.blade"
[ "$changed" = 7 ]

expect() { expect_status "$@"; controls=$((controls+1)); }

program() {
    printf '(module %s (export main) (import) (fn main (params) u64 (uses) (bounds (stack 64) (heap 0) (steps 64)) (body (return %s))))\n' "$1" "$2" > "$d/input"
}

reject() {
    if [ "$#" -eq 2 ]; then program Bad "$2"; fi
    expect "$1" "$compiler" "$mode" "$d/input" "$d/rejected" "$d/bad.btv"
    no_output "$d/rejected"
    no_output "$d/bad.btv"
}

printf Blade > "$d/expected"
cmp "$d/expected" "$d/legacy.roundtrip"
controls=0
total=0
for mode in dev release; do
    case $mode in dev) compiler=$boot/blade1 ;; release) compiler=$boot/blade_rel ;; esac
    case $mode in dev) flag=--mode=dev ;; release) flag=build ;; esac
    fresh_build "$d/std" "$compiler" "$flag" "$d/linux.blade" "$d/slab.blade" "$d/sort.blade" "$d/ring.blade" \
        src/std/ct.blade src/std/sha256.blade test/blade/ops.blade \
        test/blade/support.blade test/blade/std.blade
    std=$("$d/std" "$d/$mode.roundtrip")
    [ "$std" = "$legacy" ]
    verify_both 0 "$d/std"
    cmp "$d/expected" "$d/$mode.roundtrip"
    fresh_build "$d/pipeline" "$compiler" "$flag" src/lex.blade src/parse.blade src/fmt.blade \
        src/check.blade src/mir.blade src/vcgen.blade src/kernel.blade \
        src/solver.blade src/opt.blade src/x64.blade src/elf64.blade src/tval.blade \
        test/blade/support.blade test/blade/compiler.blade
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
    expect 46 "$compiler" "$flag" "$d/input" -o "$d/rejected" 2>"$d/error"
    no_output "$d/rejected"
    program Good '(+ 3 6)'
    "$compiler" "$mode" "$d/input" "$d/$mode" "$d/$mode.btv"
    test -s "$d/$mode.btv"
    expect 9 "$d/$mode"
done
printf 'native checks=%d controls=%d\n' "$total" "$controls"
