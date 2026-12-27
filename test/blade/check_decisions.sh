#!/bin/sh
case $0 in */*) . "${0%/*}/unit_common.sh" ;; *) . ./unit_common.sh ;; esac
src=test/blade/decisions.blade
checks=0 controls=0
fail() { printf 'decisions: %s\n' "$*" >&2; exit 1; }
status() {
    want=$1; shift
    rc=0
    "$@" >"$d/out" 2>"$d/log" || rc=$?
    [ "$rc" = "$want" ] || { cat "$d/log" >&2; fail "$*: expected $want, got $rc"; }
}
# Every tested condition prints its letter. The scrutinee prints s once.
observe() {
    status 42 "$1"; printf as >"$d/want"; cmp "$d/out" "$d/want"
    status 12 "$1" x; printf abs >"$d/want"; cmp "$d/out" "$d/want"
    status 48 "$1" x y; cmp "$d/out" "$d/want"
    checks=$((checks+3))
}
"$bin/lisp0" test/blade/lisp0_check.lisp erase "$src" >"$d/erased"
for compiler in "$bin/blade0" "$bin/blade1" "$blade"; do
    "$compiler" core "$src"
    "$compiler" fmt "$src" >"$d/canonical"; cmp "$src" "$d/canonical"
    "$compiler" fmt "$d/canonical" >"$d/again"; cmp "$d/canonical" "$d/again"
    "$compiler" audit "$src" >"$d/audit"
    [ -s "$d/audit" ]
    expect_miss 'audit leaked body' grep -E '[(](cond|match|case|on|body|proof)' "$d/audit"
    "$compiler" audit --status "$src" >"$d/status"
    expect_output 'proved_clauses=2 unproved_clauses=1 unproved_export_clauses=1 unproved_bounds=12' \
        grep '^proved_clauses=' "$d/status"
    checks=$((checks+5))
done
for tier in boot dev release; do
    compile() {
        rm -f "$2"
        if [ "$tier" = boot ]; then
            "$bin/lisp0" boot/boot.lisp "$1" -o "$2"; chmod +x "$2"
        else
            "$blade" "--mode=$tier" "$1" -o "$2"; "$blade" verify "$2"
        fi
    }
    compile "$src" "$d/program"; observe "$d/program"
    compile "$d/erased" "$d/plain"; cmp "$d/program" "$d/plain"
    checks=$((checks+1))
    if [ "$tier" != boot ]; then
        rm -f "$d/bounded"
        "$blade" "--mode=$tier" --nonfunc "$src" -o "$d/bounded"
        cmp "$d/program" "$d/bounded"
        checks=$((checks+1))
    fi
done
"$blade" build "$src" -o "$d/published"; "$blade" verify "$d/published"; observe "$d/published"
# Unchanged declarations move left, stay put or move right after lowering.
shifted() {
    cat >"$d/shift" <<END
(module Shift (export main) (import)
  (fn first (params) u64 (uses linux) (bounds (stack 256) (steps 256)) $1)
  (fn main (params) u64 (uses linux) (bounds (stack 512) (steps 512))
    (body (return (+ (first) $2)))))
END
}
arms= fallback='(body (return 0))' hit='(body (return 40))'
plain=$fallback
for n in 1 2 3; do
    guard="(== (argc) $n)"; arms="(on $guard $hit)$arms"
    plain="(body (if $guard $hit $plain))"
    choice="(body (cond $arms $fallback))"
    shifted "$plain" 2; "$blade" build "$d/shift" -o "$d/if"
    shifted "$choice" 2; "$blade" build "$d/shift" -o "$d/cond"
    cmp "$d/if" "$d/cond"; status 42 "$d/cond"
    shifted "$plain" missing; status 12 "$blade" build "$d/shift" -o "$d/reject"
    grep -Fq "$d/shift:4:" "$d/log" || fail "wrong error line after $n arms"
    cp "$d/log" "$d/expected"
    shifted "$choice" missing; status 12 "$blade" build "$d/shift" -o "$d/reject"
    cmp "$d/expected" "$d/log"; [ ! -e "$d/reject" ] || fail 'published shifted error'
    checks=$((checks+2)); controls=$((controls+2))
done
# The small scalar pipeline accepts the same conditional as nested ifs.
cat >"$d/scalar" <<'EOF'
(module Scalar (export main) (import)
  (fn main (params) u64 (bounds (stack 128) (steps 256))
    (body (var x u64 1) (cond (on false (body (set! x 2)))
      (on true (body (set! x 42))) (body (set! x 3))) (return x))))
EOF
for tier in dev release; do
    rm -f "$d/ssa" "$d/cert"
    "$blade" "$tier" "$d/scalar" "$d/ssa" "$d/cert"; status 42 "$d/ssa"
    [ -s "$d/cert" ]; checks=$((checks+1))
done
module() {
    printf '(module Bad (export main) (import) (enum Flag u8 (A 1) (B 2)) (enum E u8 (Empty 0) (Item 1 u64)) (fn main (params) u64 (bounds (stack 256) (steps %s)) (body %s (return 0))))\n' "${2:-256}" "$1" >"$d/bad"
}
reject() {
    for mode in dev release; do
        rm -f "$d/reject"
        status "$1" "$blade" "--mode=$mode" --nonfunc "$d/bad" -o "$d/reject"
        [ ! -e "$d/reject" ] || fail 'published rejected source'
        controls=$((controls+1))
    done
}
while IFS='|' read -r rc stmt; do
    module "$stmt"; reject "$rc"
    if [ "$rc" = 3 ]; then status 3 "$blade" fmt "$d/bad"; fi
    rm -f "$d/invalid-boot"
    status 1 "$bin/lisp0" boot/boot.lisp "$d/bad" -o "$d/invalid-boot"
    [ -s "$d/log" ] || fail "missing boot diagnostic for $stmt"
    [ ! -e "$d/invalid-boot" ]; controls=$((controls+1))
done <<'EOF'
3|(cond (on true (body)))
3|(cond (body))
3|(cond (on true false (body)) (body))
3|(match Flag.A)
3|(match Flag.A (case A x y (body)))
3|(match (case A (body)))
45|(cond (on true (body)) (on 3 (body)) (body))
36|(match 1 (case A (body)) (case B (body)))
36|(match Flag.A (case A (body)))
36|(match Flag.A (case A (body)) (case A (body)))
23|(match Flag.A (case X (body)) (case B (body)))
36|(match Flag.A (case A x (body)) (case B (body)))
36|(match (Item 2) (case Empty (body)) (case Item (body)))
36|(match (Empty) (case Empty v (body)) (case Item x (body)))
12|(match (Item 2) (case Empty (body)) (case Item v (body))) (return v)
EOF
module '(cond (on true (body)) (body))' 3; reject 53
module '(match Flag.A (case A (body)) (case B (body)))' 12; reject 53
# Check that facts cannot outlive guards, writes or a payload conversion.
for body in '(cond (on (< x 9) (body (return x))) (body (return 0)))' \
    '(cond (on (< x 8) (body)) (body)) (return x)' \
    '(cond (on (< x 8) (body (set! y 8))) (body)) (return y)' \
    '(match (Take 8) (case Take v (body (return v))) (case Skip (body (return 0))))'; do
    cat >"$d/bad" <<EOF
(module ProofGuard (export main) (import) (enum Choice u8 (Take 1 u64) (Skip 2))
  (fn test (params (x u64)) u64 (bounds (stack 512) (steps 256))
    (spec (ensures (<= result 7))) (body (var y u64 0) $body))
  (fn main (params) u64 (bounds (stack 1024) (steps 512)) (body (return (test 8)))))
EOF
    reject 6
done
# Legal source depth is not sufficient: the expanded chain must also fit.
text='(cond'; i=0
while [ "$i" -lt 129 ]; do text="$text (on false (body))"; i=$((i+1)); done
module "$text (body))"; "$blade" fmt "$d/bad" >"$d/formatted"; reject 3
# A tag outside the declared set must trap, not fall into the last arm.
module '(var x Flag) (match x (case A (body)) (case B (body)))'
for tier in boot dev release; do
    compile "$d/bad" "$d/trap"; status 255 "$d/trap"; controls=$((controls+1))
done
# Neither a secret guard nor a secret tag can drive a CT branch.
for stmt in '(cond (on (== x 1) (body (return 1))) (body (return 0)))' \
    '(match x (case A (body (return 1))) (case B (body (return 0))))'; do
    cat >"$d/bad" <<EOF
(module Secret (export main) (import) (enum Flag u8 (A 1) (B 2))
  (fn leak (params (x Flag)) u64 (meta ct true) (bounds (stack 256) (steps 256)) (body $stmt))
  (fn main (params) u64 (bounds (stack 256) (steps 256)) (body (return 0))))
EOF
    for mode in dev release; do
        rm -f "$d/leak"
        "$blade" "--mode=$mode" "$d/bad" -o "$d/leak"
        [ -s "$d/leak" ]
        status 8 "$blade" verify "$d/leak"; controls=$((controls+1))
    done
    status 8 "$blade" build "$d/bad" -o "$d/denied"; [ ! -e "$d/denied" ]; controls=$((controls+1))
done
printf 'decision_checks=%d decision_controls=%d\n' "$checks" "$controls"
