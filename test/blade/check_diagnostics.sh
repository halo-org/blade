#!/bin/sh
# Linux x86-64. Verify structured compiler diagnostics across all compilation
# and verification phases using only the 12-utility POSIX subset.
set -eu
case $0 in */*) . "${0%/*}/check_common.sh" ;; *) . ./check_common.sh ;; esac
check_root
bin=${1:-build}
if [ "$#" = 0 ]; then ./bootstrap.sh "$bin"; fi
check_workspace "$bin/diagnostics.XXXXXXXX"

checks=0
controls=0
fail() { printf 'diagnostics FAIL: %s\n' "$*" >&2; exit 1; }

# Run both Dev (blade1) and Release (blade_rel), require identical stderr,
# exact exit status, empty stdout, and verify each required substring.
run_pair() {
    while [ "$#" -gt 0 ] && [ "$1" != -- ]; do shift; done
    [ "${1:-}" = -- ] || fail "$name: missing -- separator"
    shift

    rm -f "$d/out.elf" "$d/out.cert"
    for cc in blade1 blade_rel; do
        rc=0
        "$bin/$cc" "$@" >"$d/stdout" 2>"$d/$cc.err" || rc=$?
        if [ "$rc" -ne "$want" ]; then
            cat "$d/$cc.err" >&2
            fail "$name ($cc): expected exit $want, got $rc"
        fi
        if [ -s "$d/stdout" ]; then
            fail "$name ($cc): unexpected stdout"
        fi
        if [ -e "$d/out.elf" ] || [ -e "$d/out.cert" ]; then
            fail "$name ($cc): published output artifact on failure"
        fi
    done
    cmp "$d/blade1.err" "$d/blade_rel.err" || {
        printf 'blade1 stderr:\n' >&2; cat "$d/blade1.err" >&2
        printf 'blade_rel stderr:\n' >&2; cat "$d/blade_rel.err" >&2
        fail "$name: dev/release stderr mismatch"
    }
}
expect_diag() {
    name=$1 want=$2
    shift 2
    # run_pair shifts its own arguments. Keep the original patterns here,
    # without evaluating paths or diagnostic fragments as shell syntax.
    run_pair "$@"
    for pat do
        if [ "$pat" = -- ]; then break; fi
        grep -Fq -- "$pat" "$d/blade_rel.err" || {
            cat "$d/blade_rel.err" >&2
            fail "$name: missing diagnostic text: $pat"
        }
        checks=$((checks + 1))
    done
    controls=$((controls + 1))
}

# 1. CLI & I/O (including decoded Linux errnos)
expect_diag cli-empty 1 'error[E001]:' 'no command specified' 'usage:' --
expect_diag cli-mode 1 'error[E001]:' '--mode=turbo' -- --mode=turbo test/blade/ct_verify_entry.blade -o "$d/out.elf"
expect_diag cli-dup-flag 1 'error[E001]:' 'duplicate option' '--cache' -- build --cache --cache test/blade/ct_verify_entry.blade -o "$d/out.elf"
expect_diag cli-missing-o 1 'error[E001]:' '--output' -- build test/blade/ct_verify_entry.blade --output "$d/out.elf"
expect_diag io-enoent 3 'error[E003]:' 'ENOENT' "$d/absent.blade" -- check "$d/absent.blade"
ln -s /tmp/nonexistent-blade-target "$d/sym"
expect_diag io-eloop 2 'error[E002]:' 'ELOOP' 'symbolic link' -- build test/blade/ct_verify_entry.blade -o "$d/sym"
mkdir "$d/dir"
expect_diag io-eisdir 2 'error[E002]:' 'EISDIR' 'directory' -- build test/blade/ct_verify_entry.blade -o "$d/dir"

# 2. Lexer diagnostics
for comment in '; comment' '// comment' '/* comment */'; do
    printf '%s\n' "$comment" '(module A (export) (import) (type T u8))' >"$d/lex_comment.blade"
    expect_diag lex-comment 3 'error[E003]:' 'comments are not allowed' '--> ' ':1:1' '^' \
        'remove the comment' 'spec or a test' -- check "$d/lex_comment.blade"
done

printf '(module A (export main) (import)\n  (fn main (params) u64 (bounds (stack 64) (steps 64)) (body (return + 1 2))))\n' >"$d/lex_op.blade"
expect_diag lex-op 3 'error[E003]:' 'operator must appear at the start of a parenthesized form' ':2:' '^' -- check "$d/lex_op.blade"

printf '(module A (export) (import) (meta s "unterminated))\n' >"$d/lex_str_nl.blade"
expect_diag lex-str-nl 3 'error[E003]:' 'raw newline inside string literal' ':::' 'string started here' -- check "$d/lex_str_nl.blade"

printf '(module A (export) (import) (meta s "unterminated))' >"$d/lex_str.blade"
expect_diag lex-str 3 'error[E003]:' 'unterminated string literal' ':1:' '^' -- check "$d/lex_str.blade"

printf '(module A (export main) (import)\n  (fn main (params) u64 (bounds (stack 64) (steps 64)) (body (return 0123))))\n' >"$d/lex_zero.blade"
expect_diag lex-zero 3 'error[E003]:' 'leading zeros' ':2:' '^' -- check "$d/lex_zero.blade"

printf '(module A (export main) (import)\n  (fn main (params) u64 (bounds (stack 64) (steps 64)) (body (return -5))))\n' >"$d/lex_neg.blade"
expect_diag lex-neg 3 'error[E003]:' 'negative integer literals' ':2:' '^' -- check "$d/lex_neg.blade"

# Keep 120 display columns, replacing tabs, control and non-ASCII bytes with spaces.
printf '\t%114s\200\037\177~ZTAIL\r\n' ';' >"$d/lex_clip.blade"
expect_diag lex-clip 3 'lex_clip.blade:1:115' "$(printf '   | %115s unexpected' '^')" \
    -- check "$d/lex_clip.blade"
grep -Fxq "$(printf ' 1 | %115s   ~Z' ';')" "$d/blade_rel.err" || fail 'clipped snippet'

# 3. Parser diagnostics (typo suggestion + secondary enclosing form span)
printf '(module A (export main) (import)\n  (fn main (params) u64 (bounds (stack 64) (steps 64))\n    (body (whne true (body (return 1))) (return 0))))\n' >"$d/parse_typo.blade"
expect_diag parse-typo 3 'error[E003]:' "unexpected 'whne'" ':3:12' ':::' "did you mean '(when ...)'?" -- check "$d/parse_typo.blade"

printf '(module A (export main) (import)\n  (fn main (params) u64 (bounds (stack 64) (steps 64))\n    (body (return 0))\n' >"$d/parse_eof.blade"
expect_diag parse-eof 3 'error[E003]:' 'unexpected end of file' ':::' 'unclosed form started here' -- check "$d/parse_eof.blade"

printf '(module A (export) (import) (type T u8)))\n' >"$d/parse_close.blade"
expect_diag parse-close 3 'error[E003]:' "unexpected closing ')'" ':1:41' '^' -- check "$d/parse_close.blade"

# 4. Core subset
expect_diag not-core 4 'Not Core:' 'error[E004]:' 'outside Blade Core' '--> ' '^' -- core bench/blade/simd_dot.blade

# 5. Scope, ambiguity, imports, entry point
cat >"$d/unresolved.blade" <<'EOF'
(module U (export main) (import)
  (fn main (params) u64 (bounds (stack 64) (steps 64))
    (body (let total 42) (return totla))))
EOF
expect_diag scope-typo 12 'error[E012]:' "unresolved name 'totla'" ':3:34' "did you mean 'total'?" -- build "$d/unresolved.blade" -o "$d/out.elf"

cat >"$d/amb_a.blade" <<'EOF'
(module ModA (export helper) (import)
  (fn helper (params) u64 (bounds (stack 64) (steps 64)) (spec (ensures (== result 1))) (body (return 1))))
EOF
cat >"$d/amb_b.blade" <<'EOF'
(module ModB (export helper) (import)
  (fn helper (params) u64 (bounds (stack 64) (steps 64)) (spec (ensures (== result 2))) (body (return 2))))
EOF
cat >"$d/amb_app.blade" <<'EOF'
(module App (export main) (import ModA ModB)
  (fn main (params) u64 (bounds (stack 64) (steps 64)) (body (return (helper)))))
EOF
expect_diag scope-ambig 11 'error[E011]:' "ambiguous name 'helper'" "'ModA'" "'ModB'" ':::' -- build "$d/amb_a.blade" "$d/amb_b.blade" "$d/amb_app.blade" -o "$d/out.elf"

cat >"$d/imp_lib.blade" <<'EOF'
(module MathLib (export add1) (import)
  (fn add1 (params (x u64)) u64 (bounds (stack 64) (steps 64)) (spec (ensures (== result (+ x 1)))) (body (return (+ x 1)))))
EOF
cat >"$d/imp_app.blade" <<'EOF'
(module App (export main) (import MathLbi)
  (fn main (params) u64 (bounds (stack 64) (steps 64)) (body (return 0))))
EOF
expect_diag import-typo 4 'error[E004]:' "imported module 'MathLbi' was not provided" "did you mean 'MathLib'?" -- build "$d/imp_lib.blade" "$d/imp_app.blade" -o "$d/out.elf"

cat >"$d/unexp_main.blade" <<'EOF'
(module App (export) (import)
  (fn main (params) u64 (bounds (stack 64) (steps 64)) (body (return 0))))
EOF
expect_diag main-unexported 4 'error[E004]:' "entry point 'main' must be exported" ':::' "add 'main' to '(export ...)'" -- build "$d/unexp_main.blade" -o "$d/out.elf"

# 6. Types, arity, fields, mutability, layout, exhaustive match
cat >"$d/type_err.blade" <<'EOF'
(module Ty (export main) (import)
  (fn main (params) u64 (bounds (stack 64) (steps 64)) (body (return true))))
EOF
expect_diag type-mismatch 21 'error[E021]:' "expected 'u64', found 'bool'" ':2:' '^' -- build "$d/type_err.blade" -o "$d/out.elf"

# Check both index lowering paths, len and a buffer in a non-first position.
while read -r mode column found token statement; do
    cat >"$d/buffer.blade" <<BLADE
(module A (export main) (import)
  (struct Point (x u64))
  (fn main (params) u64 (bounds (stack 512) (steps 512))
    (body
      (let count (u32 3))
      (let point (Point 9))
      $statement)))
BLADE
    expect_diag "buffer-$column" 20 "error[E020]: expected slice or array value, found '$found'" \
        "buffer.blade:7:$column" "^ requires a '(slice T)'" "Core check failed: $token" \
        -- "$mode" "$d/buffer.blade" -o "$d/out.elf"
done <<'EOF_CASES'
build           20 u32   count (return (len count))
--mode=dev      19 bool  true  (return (at true 0))
--mode=release  12 u32   count (put count 0 1) (return 0)
build           32 Point point (return (len (view-as u8 point)))
EOF_CASES

cat >"$d/arity_err.blade" <<'EOF'
(module Ar (export main) (import)
  (fn add2 (params (a u64) (b u64)) u64 (bounds (stack 64) (steps 64)) (body (return (+ a b))))
  (fn main (params) u64 (bounds (stack 128) (steps 64)) (body (return (add2 1)))))
EOF
expect_diag call-arity 34 'error[E034]:' "wrong number of arguments in call to 'add2': expected 2, found 1" ':::' -- build "$d/arity_err.blade" -o "$d/out.elf"

arity_case() {
    printf '%s\n' '(module Ar (export main) (import)' "  $1" \
        '  (fn main (params) u64 (uses linux) (bounds (stack 256) (steps 256))' \
        "    (body (return ($2)))))" >"$d/arity.blade"
}
maybe='(enum Maybe u8 (No 0) (Yes 1 u64))'
while IFS='|' read -r op counts args; do
    arity_case "$maybe" "$op $args"
    expect_diag "arity-$op" 34 "error[E034]: wrong number of arguments in call to '$op': expected $counts" \
        'arity.blade:4:20' '^ mismatched argument count here' -- build "$d/arity.blade" -o "$d/out.elf"
    if [ "$op" != Yes ]; then
        expect_miss "unexpected declaration for $op" grep -q '^  ::: ' "$d/blade_rel.err"
    fi
done <<'EOF_CASES'
select|3, found 2|false (+ 1 2)
u64|1, found 2|1 2
Yes|1, found 0|
add32|at least 2, found 1|1
mmap|1 or 2, found 3|1 2 3
EOF_CASES
arity_case "$maybe" 'select false (+ 1 2) 0'
for cc in blade1 blade_rel; do
    fresh_build "$d/out.elf" "$bin/$cc" build "$d/arity.blade"
    "$d/out.elf"
done

# A local declaration shadows the variadic builtin.
arity_case '(fn add32 (params (x u64)) u64 (bounds (stack 64) (steps 64)) (body (return x)))' 'add32 1 2'
expect_diag arity-shadow 34 "call to 'add32': expected 1, found 2" 'arity.blade:4:20' \
    "::: $d/arity.blade:2:7" -- build "$d/arity.blade" -o "$d/out.elf"

cat >"$d/field_err.blade" <<'EOF'
(module Fld (export main) (import)
  (struct Point (layout 16 8) (xpos u64 0) (ypos u64 8))
  (fn main (params) u64 (bounds (stack 128) (steps 64))
    (body (let p (Point 1 2)) (return (field p xpso)))))
EOF
expect_diag field-typo 23 'error[E023]:' "unknown field 'xpso' on struct 'Point'" "did you mean 'xpos'?" "available fields on 'Point'" -- build "$d/field_err.blade" -o "$d/out.elf"

cat >"$d/mut_err.blade" <<'EOF'
(module Mu (export main) (import)
  (fn poke (params (s (slice u8))) u64 (bounds (stack 64) (steps 64))
    (body (when (> (len s) 0) (body (put s 0 1))) (return 0)))
  (fn main (params) u64 (bounds (stack 64) (steps 64)) (body (return (poke "a")))))
EOF
expect_diag mut-slice 43 'error[E043]:' "cannot write through immutable '(slice ...)'" 'mut-slice' -- build "$d/mut_err.blade" -o "$d/out.elf"

cat >"$d/layout_err.blade" <<'EOF'
(module L (export main) (import)
  (struct Bad (layout 16 8) (a u64 0) (b u64 4))
  (fn main (params) u64 (bounds (stack 64) (steps 64)) (body (return 0))))
EOF
expect_diag layout-overlap 42 'error[E042]:' "invalid layout on 'Bad'" 'field offset overlaps previous field (4 vs 8)' ':::' -- build "$d/layout_err.blade" -o "$d/out.elf"

cat >"$d/match_miss.blade" <<'EOF'
(module M (export main) (import)
  (enum Color u8 (Red 0) (Green 1) (Blue 2 u8))
  (fn main (params) u64 (bounds (stack 128) (steps 64))
    (body (let c (Red))
      (match c (case Red (body (return 1))) (case Green (body (return 2)))))))
EOF
expect_diag match-missing 36 'error[E036]:' "non-exhaustive 'match' on enum 'Color': missing variant 'Blue'" ':::' '(case Blue payload' -- build "$d/match_miss.blade" -o "$d/out.elf"

cat >"$d/match_dup.blade" <<'EOF'
(module M (export main) (import)
  (enum Color u8 (Red 0) (Green 1))
  (fn main (params) u64 (bounds (stack 128) (steps 64))
    (body (let c Color.Red)
      (match c (case Red (body (return 1))) (case Red (body (return 2)))))))
EOF
expect_diag match-dup 36 'error[E036]:' "duplicate 'match' arm" ':::' 'first matched here' -- build "$d/match_dup.blade" -o "$d/out.elf"

# 7. Audit / contracts, generics, proofs, nonfunc, purity
cat >"$d/audit_taut.blade" <<'EOF'
(module A (export f) (import)
  (fn f (params (x u64)) u64 (bounds (stack 64) (steps 64))
    (spec (ensures (== result result))) (body (return x))))
EOF
expect_diag audit-taut 4 'error[E004]:' "trivial or tautological postcondition in 'f'" ':3:' '^' -- audit "$d/audit_taut.blade"

cat >"$d/audit_admit.blade" <<'EOF'
(module A (export f) (import)
  (fn f (params (x u64)) u64 (bounds (stack 64) (steps 64))
    (spec (ensures (== result x))) (proof (by admit)) (body (return x))))
EOF
expect_diag audit-admit 4 'error[E004]:' "forbidden unproven proof step 'admit'" ':3:' '^' -- audit "$d/audit_admit.blade"

cat >"$d/gen_arity.blade" <<'EOF'
(module G (export main) (import)
  (fn id (generic T) (params (x T)) T (bounds (stack 64) (steps 64)) (body (return x)))
  (instance id-u64 id u64 u32)
  (fn main (params) u64 (bounds (stack 128) (steps 128)) (body (return (id-u64 1)))))
EOF
expect_diag generic-arity 4 'Invalid generic declaration or instance:' 'too many type or operation arguments' ':::' -- build "$d/gen_arity.blade" -o "$d/out.elf"

cat >"$d/coins.blade" <<'EOF'
(module Coins (export Coin mint price project) (import)
  (type Coin CoinImpl)
  (struct CoinImpl (amount u64))
  (fn mint (params (n u64)) Coin (bounds (stack 128) (steps 128))
    (spec (ensures (worth result n))) (body (return (CoinImpl n))))
  (fn price (params (x Coin)) u64 (uses (read x)) (bounds (stack 128) (steps 128))
    (spec (ensures (worth x result))) (body (return x.amount)))
  (fn project (generic T (needs work (params (x T)) u64))
    (params (data T)) u64 (bounds (stack 512) (steps 1024))
    (spec (ensures (== result (work data)))) (body (return (work data)))))
EOF
coin_case() {
    cat >"$d/client.blade" <<EOF
(module App (export main) (import Coins)
  (instance value project Coin price)
  (fn main (params) u64 (bounds (stack 2048) (steps 4096))
    (body (let c (mint 42)) (return $1))))
EOF
}
coin_case '(project c)'
expect_diag generic-call 30 'error[E030]: cannot call a generic function directly' \
    "--> $d/client.blade:4:38" '^^^^^^^ expected an instance name' \
    "::: $d/coins.blade:8:7" "call the name declared by '(instance name template ...)' instead" \
    -- build "$d/client.blade" "$d/coins.blade" -o "$d/out.elf"
coin_case '(field c amonut)'
expect_diag private-field 23 'error[E023]: private record representation' 'client.blade:4:38' \
    'use an exported constructor or operation' -- build "$d/client.blade" "$d/coins.blade" -o "$d/out.elf"
expect_miss 'suggested private member' grep -Eq 'CoinImpl|amount|did you mean|available fields' "$d/blade_rel.err"
coin_case '(value c)'
for cc in blade1 blade_rel; do
    fresh_build "$d/out.elf" "$bin/$cc" build "$d/client.blade" "$d/coins.blade"
    expect_status 42 "$d/out.elf"
done

cat >"$d/vc_div.blade" <<'EOF'
(module D (export main) (import)
  (fn main (params) u64 (bounds (stack 64) (steps 64)) (body (return (/ 10 0)))))
EOF
expect_diag vc-div0 6 'Unproved VC: arithmetic' 'possible division or remainder by zero' ':2:' '^' -- build "$d/vc_div.blade" -o "$d/out.elf"

cat >"$d/nf_steps.blade" <<'EOF'
(module S (export main) (import)
  (fn work (params) u64 (bounds (stack 64) (steps 10))
    (body (var s u64 0) (for i 0 5 (body (set! s (+ s i)))) (return s)))
  (fn main (params) u64 (bounds (stack 128) (steps 1000)) (body (return (work)))))
EOF
expect_diag nonfunc-steps 53 'steps budget: work' "error[E053]: function 'work' exceeds declared steps budget" \
    'nf_steps.blade:2:51' 'nf_steps.blade:3:26' 'declared steps budget is 10 steps, requires at least 30 steps' \
    "increase '(steps ...)' to at least 30" -- build --nonfunc "$d/nf_steps.blade" -o "$d/out.elf"

loop_probe() {
    cat >"$d/loop.blade" <<EOF
(module S (export main) (import)
  (fn scan (params (xs (slice u8))) u64 (bounds (stack 128) (steps 2048))
    (body
      $1
      (for i 0 $2 (body))
      (return 0)))
  (fn main (params) u64 (bounds (stack 256) (steps 4096)) (body (return (scan "abc")))))
EOF
}
loop_probe '' '(len xs)'
expect_diag nonfunc-expression 53 'steps budget: scan' "error[E053]: cannot bound step cost of function 'scan'" \
    'loop.blade:5:17' 'loop upper bound must be an integer literal or a name' 'loop.blade:2:7' \
    '(let n (len ...))' '(assert (<= n N))' '(for i 0 n ...)' -- build --nonfunc "$d/loop.blade" -o "$d/out.elf"
expect_miss 'raising the budget cannot fix an unknown cost' grep -Fq 'increase' "$d/blade_rel.err"
loop_probe '(var n u64 (len xs))' n
expect_diag nonfunc-mutable 53 'steps budget: scan' 'loop.blade:5:16' 'mutable, aliased or shadowed' \
    -- build --nonfunc "$d/loop.blade" -o "$d/out.elf"
loop_probe '(let n (len xs))' n
expect_diag nonfunc-unguarded 53 'steps budget: scan' 'loop.blade:5:16' 'no loop bound below the u64 maximum' \
    '(when (> n N)' -- build --nonfunc "$d/loop.blade" -o "$d/out.elf"
loop_probe '(let n (len xs)) (assert (<= n 16))' n
"$bin/blade_rel" build --nonfunc "$d/loop.blade" -o "$d/guarded"
"$d/guarded"
loop_probe '' 4096
expect_diag nonfunc-trip-count 53 'steps budget: scan' "function 'scan' exceeds declared steps budget" \
    'requires at least 16390 steps' 'loop.blade:5:8' -- build --nonfunc "$d/loop.blade" -o "$d/out.elf"
expect_diag nonfunc-start 53 'steps budget: main' 'header-call.blade:12:15' 'loop start must be an integer literal or a name' \
    'bind the start expression' -- build --nonfunc test/blade/nonfunc/header-call.blade test/blade/nonfunc/lib.blade -o "$d/out.elf"
expect_diag nonfunc-overflow 53 'steps budget: main' 'overflow.blade:12:12' 'required step product overflows u64' \
    'reduce the iteration count' -- build --nonfunc test/blade/nonfunc/overflow.blade -o "$d/out.elf"

cat >"$d/fuel.blade" <<'EOF'
(module S (export main) (import)
  (fn down (params (n u64)) u64 (bounds (stack 256) (steps 2048))
    (proof (decreases n))
    (body (when (== n 0) (body (return 0))) (return (down (- n 1)))))
  (fn main (params) u64 (bounds (stack 512) (steps 4096)) (body (return (down 1)))))
EOF
expect_diag nonfunc-recursion 53 'steps budget: down' 'fuel.blade:3:23' 'recursive depth plus the base case overflows u64' \
    'use a narrower unsigned parameter' -- build --nonfunc "$d/fuel.blade" -o "$d/out.elf"

cat >"$d/sans_io.blade" <<'EOF'
(module Pure (pure) (export main) (import)
  (fn main (params) u64 (uses linux) (bounds (stack 64) (steps 64))
    (body (call write 1 "hi") (return 0))))
EOF
expect_diag pure-linux 56 'pure: Pure.main: linux' 'error[E056]:' ':2:' '^' ':::' 'pure module declared here' -- build "$d/sans_io.blade" -o "$d/out.elf"
cat >"$d/effect.blade" <<'EOF'
(module Missing (export) (import)
  (effect Clock (op tick (params) u32))
  (fn read-time (params) u32 (bounds (stack 64) (steps 64))
    (body (return (Clock.tick)))))
EOF
expect_diag unbound-op 4 "error[E004]: unhandled effect 'Clock'" 'effect.blade:4:20' 'effect.blade:2:11' 'effect declared here' 'handle' -- check "$d/effect.blade"
cat >"$d/escape.blade" <<'EOF'
(module Outside (export main) (import)
  (fn main (params) u64 (bounds (stack 64) (steps 64))
    (body (escape 0))))
EOF
expect_diag misplaced-escape 4 'error[E004]: escape outside handler operation' 'escape.blade:3:12' 'escape.blade:2:4' -- check "$d/escape.blade"
cat >"$d/opaque.blade" <<'EOF'
(module Signature (export Pick) (import)
  (effect Pick (op readone (params) u32
    (spec (ensures (valid result))))))
EOF
expect_diag opaque-op 4 'error[E004]: unsupported operation contract' 'opaque.blade:3:6' 'opaque.blade:2:17' -- check "$d/opaque.blade"



# 8. Manifest & Cache
cat >"$d/manifest.blade" <<'EOF'
(module PlanFile (export) (import)
  (meta rows (row bad riscv64-linux release))
  (meta source App "imp_app.blade" true))
EOF
expect_diag manifest-target 4 'Manifest: unknown target: riscv64-linux' 'error[E004]:' ':2:23' 'x86_64-linux' -- check --manifest "$d/manifest.blade" --all-rows

cat >"$d/cyc_a.blade" <<'EOF'
(module A (export main) (import B)
  (fn main (params) u64 (bounds (stack 64) (steps 64)) (body (return 0))))
EOF
cat >"$d/cyc_b.blade" <<'EOF'
(module B (export) (import A) (type T u32))
EOF
expect_diag cache-cycle 8 'Cyclic module imports' 'cyc_a.blade' 'cyc_b.blade' -- build --cache "$d/cyc_a.blade" "$d/cyc_b.blade" -o "$d/out.elf"

# 9. Native ELF verification (verify & build), single-module dev, Wasm32, ARM64
"$bin/blade_rel" build test/blade/ct_verify_entry.blade -o "$d/good.elf"
cp "$d/good.elf" "$d/corrupt.elf"
printf x >>"$d/corrupt.elf"
expect_diag verify-trailer 8 'error[E008]:' 'BLADETV1' 'expected magic 0x3156544544414c42' -- verify "$d/corrupt.elf"

"$bin/blade_rel" --mode=dev test/blade/ct_verify_entry.blade test/blade/ct_verify_branch.blade -o "$d/ct.elf"
expect_diag verify-ct 8 'error[E008]:' "constant-time '(meta ct true)' check failed" 'function #1' -- verify "$d/ct.elf"

expect_diag build-ct-source 8 'error[E008]:' "constant-time '(meta ct true)' check failed" 'test/blade/ct_verify_branch.blade:5:7' 'native verification failed for this function' -- build test/blade/ct_verify_entry.blade test/blade/ct_verify_branch.blade -o "$d/out.elf"

# The first scan admits leaf, first, last. The earlier front waits for
# leaf, and call order must not give last priority over first.
cat >"$d/peaks.blade" <<'EOF'
(module Peaks (export main) (import)
  (fn main (params) u64 (bounds (stack 1024) (steps 128))
    (body (return (+ (front) (+ (last) (first))))))
  (fn front (params) u64 (bounds (stack 16) (steps 32)) (body (return (leaf))))
  (fn leaf (params) u64 (bounds (stack 16) (steps 16)) (body (return 7)))
  (fn first (params) u64 (bounds (stack 16) (steps 32)) (body (return (leaf))))
  (fn last (params) u64 (bounds (stack 16) (steps 32)) (body (return (leaf)))))
EOF
expect_diag stack-order 8 'function #3 declared 16 bytes' 'peaks.blade:6:7' '(fn first' \
    -- build "$d/peaks.blade" -o "$d/out.elf"

# Only the root exceeds its bound along this callers-first chain.
{
    printf '%s\n' '(module Chain (export main) (import)'
    fn=main i=1
    while [ "$i" -lt 1024 ]; do
        printf '(fn %s (params) u64 (bounds (stack 16376) (steps 65536)) (body (return (wrap%s))))\n' "$fn" "$i"
        fn=wrap$i i=$((i+1))
    done
    printf '(fn %s (params) u64 (bounds (stack 16) (steps 8)) (body (return 7))))\n' "$fn"
} >"$d/chain.blade"
"$bin/blade_rel" --mode=dev "$d/chain.blade" -o "$d/chain.elf"
expect_diag stack-depth 8 'function #0 declared 16376 bytes' 'native CFG peak requires 16384 bytes' \
    -- verify "$d/chain.elf"

# Neither the first nor last blocked function need be in the cycle.
cat >"$d/cycle-entry.blade" <<'EOF'
(module Callers (export main) (import Loop)
  (fn main (params) u64 (uses linux) (bounds (stack 4096) (steps 64))
    (body (return (count (argc))))))
EOF
cat >"$d/cycle-loop.blade" <<'EOF'
(module Loop (export count) (import)
  (fn count (params (n u64)) u64 (bounds (stack 2048) (steps 64))
    (body (when (== n 0) (body (return 0))) (return (+ 1 (count (- n 1))))))
  (fn late (params) u64 (bounds (stack 4096) (steps 64)) (body (return (count 7)))))
EOF
expect_diag build-cycle 8 'error[E008]:' 'unbounded call cycle' 'cycle includes function #1' \
    'unresolved stack bounds: 3' 'cycle-loop.blade:2:7' '(fn count' '^^^^^ function in the call cycle' \
    'explicit bounded stack' -- build "$d/cycle-entry.blade" "$d/cycle-loop.blade" -o "$d/out.elf"
"$bin/blade_rel" --mode=dev "$d/cycle-entry.blade" "$d/cycle-loop.blade" -o "$d/loop.elf"
expect_diag verify-cycle 8 'error[E008]:' 'cycle includes function #1' -- verify "$d/loop.elf"
expect_miss 'standalone verification cannot identify source' grep -Fq -- '-->' "$d/blade_rel.err"
expect_diag build-mutual 8 'error[E008]:' 'unbounded call cycle' 'cycle.blade:5:7' '(fn a ' \
    'function in the call cycle' -- build test/blade/nonfunc/cycle.blade -o "$d/out.elf"

expect_diag dev-type 4 'error[E004]:' 'type, mutability, borrow, or call-signature mismatch' ':2:' '^' -- dev "$d/type_err.blade" "$d/out.elf" "$d/out.cert"
expect_diag dev-div0 6 'error[E006]:' 'unproved verification condition' -- dev "$d/vc_div.blade" "$d/out.elf" "$d/out.cert"

cat >"$d/state.blade" <<'EOF'
(module Portable (export run) (import)
  (meta linear-memory true)
  (effect Log (op emit (params) unit))
  (fn run (params (a u32) (n u32) (z u32)) u32
    (bounds (stack 64) (steps 128)) (body (return n))))
EOF
for target in arm64 wasm32; do
    expect_diag "effects-$target" 4 'error[E004]: unsupported target metadata' 'state.blade:2:4' 'linear-memory' '^' -- build "--target=$target" "$d/state.blade" -o "$d/out.elf"
done
expect_diag wasm-u64 4 'Unsupported or invalid wasm32 Core: u64' 'error[E004]:' 'ct_verify_entry.blade:5:21' '^' -- build --target=wasm32 test/blade/ct_verify_entry.blade -o "$d/out.elf"

cat >"$d/bad_arm64.blade" <<'EOF'
(module BadA64 (export) (import)
  (meta arm64 (unknown-inst 0)))
EOF
expect_diag arm64-inst 7 'error[E007]:' 'invalid ARM64 instruction' ':2:16' '^' -- build --target=arm64 "$d/bad_arm64.blade" -o "$d/out.elf"

printf 'diag_checks=%d diag_controls=%d\n' "$checks" "$controls"
