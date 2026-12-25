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
