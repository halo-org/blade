#!/bin/sh
# Direct module tests; check the front-end diagnostics independently of the
# larger Core-only compiler. Each boot executable sees the same fixtures.
. "${0%/*}/unit_common.sh"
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
printf '%s boot_proof_matches=136\n' "$stats"
