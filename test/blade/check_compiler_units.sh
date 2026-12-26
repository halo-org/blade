#!/bin/sh
# Direct module tests; check the front-end diagnostics independently of the
# larger Core-only compiler. Each boot executable sees the same fixtures.
# Defer signals until unit_common has installed its cleanup trap.
interrupted=no
trap 'interrupted=yes' HUP INT TERM
case $0 in
    */*) . "${0%/*}/unit_common.sh" ;;
    *) cd ../.. || exit 1; . ./test/blade/unit_common.sh ;;
esac
[ "$interrupted" = no ]
expose vcgen 'unsafe calculate'
set -- src/lex.blade src/parse.blade src/check.blade src/mir.blade
"$bin/lisp0" boot/boot.lisp src/arena.blade "$@" src/fmt.blade src/vcgen.blade \
    test/middle_driver.blade -o "$d/boot-middle"
chmod +x "$d/boot-middle"
"$blade" --mode=release "$@" "$d/vcgen.blade" test/blade/support.blade \
    test/blade/middle_controls.blade -o "$d/middle"
arithmetic=$("$d/middle")
[ "$arithmetic" -gt 917504 ]
printf 'arithmetic_pairs=917504 arithmetic_checks=%s\n' "$arithmetic"
. test/blade/middle_cases.sh

# Let the two independent lowerings each produce a complete replay corpus.
expose kernel 'klit kmask'
set -- "$d/kernel.blade" src/solver.blade test/blade/support.blade test/blade/proof_controls.blade
"$bin/lisp0" boot/boot.lisp test/proof/mir.blade test/proof/vc.blade "$@" -o "$d/boot-proof"
chmod +x "$d/boot-proof"
"$blade" --mode=release src/lex.blade src/parse.blade src/check.blade src/mir.blade src/vcgen.blade \
    "$@" -o "$d/proof"
for program in proof boot-proof; do
    "$d/$program" >"$d/$program.stats" 2>"$d/$program.corpus" || fail "$program failed: $?"
done
cmp "$d/proof.corpus" "$d/boot-proof.corpus"
cmp "$d/proof.stats" "$d/boot-proof.stats"
IFS= read -r stats <"$d/proof.stats"
printf '%s boot_proof_matches=197\n' "$stats"

# Compile Main.backend verbatim without the CLI's competing main symbol.
expose tval 'image-proof'
{
    printf '%s\n' '(module Backend (export backend) (import Opt X64 Elf64 TVal)'
    copying=no
    while IFS= read -r line; do
        case $line in '  (fn backend') copying=yes ;; '  (fn '*) [ "$copying" = no ] || break ;; esac
        if [ "$copying" = yes ]; then printf '%s\n' "$line"; fi
    done <src/main.blade
    printf ')\n'
} >"$d/backend.blade"
set -- src/opt.blade src/x64.blade src/elf64.blade
"$blade" --mode=release src/lex.blade src/parse.blade src/check.blade src/mir.blade "$@" \
    "$d/tval.blade" "$d/backend.blade" test/blade/support.blade test/blade/backend_controls.blade -o "$d/images"
"$d/images" >"$d/backend.stats" 2>"$d/run" || fail "backend test failed: $?"
chmod +x "$d/run"
"$d/run"
IFS= read -r stats <"$d/backend.stats"
printf '%s\n' "$stats"

"$blade" --mode=release test/blade/support.blade test/blade/image_controls.blade -o "$d/elf"
"$bin/lisp0" boot/boot.lisp test/boot/inst.blade test/boot/backend.blade "$@" src/tval.blade -o "$d/probe"
chmod +x "$d/probe"
"$d/elf" "$d/probe"
"$d/elf" "$d/run"
"$d/elf" "$bin/blade0"
cli=0
probe=0
for mode in dev release; do
    "$d/images" "$mode" >"$d/reference"
    if [ "$mode" = release ]; then "$d/probe" release >"$d/out"; else "$d/probe" >"$d/out"; fi
    cmp "$d/reference" "$d/out"
    "$d/elf" "$d/out"
    chmod +x "$d/out"
    set --
    for n in 0 1 5 17; do
        while [ "$#" -lt "$n" ]; do set -- "$@" x; done
        status "$((n*8+6))" "$d/out" "$@"
        probe=$((probe+1))
    done
    # Columns: certified compile status, program exit status, expression.
    # A dash skips direct codegen. Signed casts are direct-only, so also
    # check that the certified path rejects them without emitting files.
    while read -r rc result expr; do
        printf '(module Demo (export main) (import) (fn main (params) u64 (uses) (bounds (stack 64) (heap 0) (steps 64)) (body (return %s))))\n' "$expr" >"$d/demo"
        for compiler in blade0 blade1 blade_rel; do
            target=$d/program$cli
            status "$rc" "$bin/$compiler" "$mode" "$d/demo" "$target" "$target.btv"
            if [ "$rc" = 0 ]; then
                "$d/elf" "$target" "$target.btv"
                status "$result" "$target"
            else
                [ ! -e "$target" ] && [ ! -e "$target.btv" ] || fail 'rejected source produced an artifact'
            fi
            cli=$((cli+1))
            if [ "$result" != - ]; then
                "$bin/$compiler" --mode="$mode" "$d/demo" -o "$target.direct"
                status "$result" "$target.direct"
                cli=$((cli+1))
            fi
        done
    done <<'CASES'
0 42 42
0 9 (+ 3 6)
0 42 (<< 21 1)
6 - (<< 0x8000000000000000 1)
6 - (<< 1 64)
4 - missing
6 - (/ 3 0)
6 - (+ 18446744073709551615 1)
0 1 (>> 4294967296 32)
0 1 (>> 9223372036854775808 63)
0 120 (>> 0x123456789abcdef0 32)
0 121 (>> (+ 0x123456789abcdef0 4294967296) 32)
0 127 (>> (- 0x8000000000000000 1) 56)
0 17 (>> (* 4294967296 17) 32)
4 2 (u64 (>> (+ (i64 4294967296) (i64 4294967296)) 32))
4 255 (u64 (>> (- (i64 0) (i64 4294967296)) 63))
CASES
done
printf 'boot_cli_cases=%d boot_backend_runs=%d\n' "$cli" "$probe"

"$blade" --mode=release src/lex.blade src/parse.blade src/fmt.blade test/blade/support.blade \
    test/blade/contract_source.blade test/blade/backend_interface.blade -o "$d/interface"
"$d/interface" src/opt.blade src/x64.blade src/elf64.blade src/tval.blade src/main.blade
. test/blade/library_cases.sh
