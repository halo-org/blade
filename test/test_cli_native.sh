#!/bin/bash
# Run after ./bootstrap.sh build. S1, if supplied, is a differential oracle only.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/.." ;; *) cd .. ;; esac
D=${1:-build}
blade=$D/blade_rel
cmp "$D/blade1" "$D/blade2"
cmp "$blade" "$D/blade_rel2"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

controls=0
reject() {
    local status=$1 rc=0
    shift
    "$blade" "$@" >"$tmp/out" 2>"$tmp/error" || rc=$?
    if [[ $rc != "$status" || -s $tmp/out ]]; then
        printf 'expected rc=%d, no output; got rc=%d for %s\n' "$status" "$rc" "$*" >&2
        exit 1
    fi
    controls=$((controls + 1))
}

files=(src/*.blade src/std/*.blade bench/blade/*.blade grammar/examples/*.blade)
core=()
vectors=0
for file in "${files[@]}"; do
    "$blade" fmt "$file" >"$tmp/fmt"
    cmp "$file" "$tmp/fmt"
    "$blade" audit "$file" >"$tmp/view"
    grep -q '^module ' "$tmp/view"
    grep -q '^trust ' "$tmp/view"
    if [[ -n ${S1:-} ]]; then
        "$S1" fmt "$file" >"$tmp/fmt.ref"
        cmp "$tmp/fmt" "$tmp/fmt.ref"
    fi
    case $file in
        bench/blade/simd_dot.blade|grammar/examples/sha256.blade)
            reject 4 check "$file"
            reject 4 core "$file"
            vectors=$((vectors+1)) ;;
        *) core+=("$file") ;;
    esac
done
[[ ${#files[@]} -ge 34 && $vectors == 2 ]]
"$blade" check "${core[@]}"
"$blade" core "${core[@]}"
"$blade" audit "${files[@]}" >"$tmp/all"
"$D/blade1" audit "${files[@]}" >"$tmp/dev"
cmp "$tmp/all" "$tmp/dev"
[[ $(grep -c '^module ' "$tmp/all") == "${#files[@]}" ]]
[[ $(grep -c '^trust ' "$tmp/all") == "${#files[@]}" ]]
if grep -Eq '[(](body|proof|field) |[(]tag [A-Za-z_][A-Za-z0-9_]* [A-Za-z_][A-Za-z0-9_]*[)]|[(](meta ct false|heap 0|requires true|uses)[)]' "$tmp/all"; then
    echo 'unprojected audit form' >&2
    exit 1
fi
grep -Fq 'Result.Ok' "$tmp/all"
grep -Fq 'a.used' "$tmp/all"
grep -Eq '^trust Main .*Arena[.]mmap' "$tmp/all"
printf 'native_files=%d core_files=%d full_s1_only=%d\n' "${#files[@]}" "${#core[@]}" "$vectors"
printf 'compact (lines words bytes): '; wc -lwc <"$tmp/all"
if [[ -n ${S1:-} ]]; then
    "$S1" audit "${files[@]}" >"$tmp/raw"
    printf 's1 (lines words bytes): '; wc -lwc <"$tmp/raw"
fi

# Private axioms, cyclic imports and references from a proof-only slot.
a=$tmp/a.blade
b=$tmp/b.blade
c=$tmp/c.blade
printf '%s\n' '(module Device (export) (import App) (axiom io (reliable channel)))' >"$a"
printf '%s\n' '(module Mid (export) (import Device) (axiom ok (depends Device.io)))' >"$b"
head='(module App (export run) (import Mid) (fn run (params (x u64)) u64 (meta ct false) (uses) (bounds (stack 32) (heap 0) (steps 8))'
tail='(body (return x))))'
spec='(spec (requires true) (ensures (== result x)))'
printf '%s %s (proof (by trust Device.io)) %s\n' "$head" "$spec" "$tail" >"$c"
"$blade" check "$a" "$b" "$c"
"$blade" audit "$c" "$a" "$b" >"$tmp/view"
grep -Fxq 'trust App Mid.ok Device.io' "$tmp/view"
grep -Fxq '(fn run (params (x u64)) u64 (bounds (stack 32) (steps 8)) (spec (ensures (== result x))))' "$tmp/view"
"$blade" fmt "$c" >"$tmp/fmt"
"$blade" fmt "$tmp/fmt" >"$tmp/again"
cmp "$tmp/fmt" "$tmp/again"
if [[ -n ${S1:-} ]]; then
    "$S1" fmt "$c" >"$tmp/ref"
    cmp "$tmp/ref" "$tmp/fmt"
fi
# Omitting defaults must preserve the audit and must not skip post checks.
compact='(module App (export run) (import Mid) (fn run (params (x u64)) u64 (bounds (stack 32) (steps 8))'
printf '%s (spec (ensures (== result x))) (proof (by trust Device.io)) %s\n' "$compact" "$tail" >"$c"
"$blade" audit "$c" "$a" "$b" >"$tmp/compact"
cmp "$tmp/view" "$tmp/compact"
printf '%s (spec (ensures true)) %s\n' "$compact" "$tail" >"$c"
reject 4 audit "$a" "$b" "$c"
printf '%s\n' '(module Bad (export S) (import) (struct S (layout 8 8) (inv (< self.missing 3)) (x u64 0)))' >"$c"
reject 4 audit "$c"
# Move the module close after an otherwise well-formed, canonical late axiom.
formatted=$(<"$tmp/fmt")
printf '%s\n' "${formatted%?}" >"$tmp/late"
printf '\n  (axiom hidden true))\n' >>"$tmp/late"
reject 3 check "$tmp/late"
reject 3 audit "$a" "$tmp/late"
reject 3 fmt "$tmp/late"
if [[ -n ${S1:-} ]]; then
    status=0
    "$S1" check "$tmp/late" 2>"$tmp/error" || status=$?
    [[ $status == 1 ]]
    grep -q 'invalid S1 syntax' "$tmp/error"
fi
reject 1 fmt "$a" "$b"
reject 1 check
reject 3 check "$tmp/missing"
printf '%s\n' '(module Oops (export) (import) (type X u8)) ; comment' >"$tmp/bad"
reject 3 check "$a" "$tmp/bad"
reject 3 fmt "$tmp/bad"
reject 3 audit "$a" "$tmp/bad"
for post in true false '(== result result)' '(== (field x a) (field x a))' \
            '(or ok (not ok))' '(implies false (> result x))' '(<= 2 3)' \
            '(and true true)' '(not false)' '(or ok true)' '(== 1 0x1)'; do
    printf '%s (spec (requires true) (ensures %s)) %s\n' "$head" "$post" "$tail" >"$c"
    reject 4 audit "$a" "$b" "$c"
done
for clause in '' '(spec (requires false) (ensures (== result x)))' \
              "$spec (proof (by trust ghost))" "$spec (proof (by admit))"; do
    printf '%s %s %s\n' "$head" "$clause" "$tail" >"$c"
    reject 4 audit "$a" "$b" "$c"
done
printf '%s\n' '(module Bad (export missing) (import) (type A u64))' >"$c"
reject 4 audit "$c"
printf '%s\n' '(module Bad (export) (import) (axiom a (depends typo)))' >"$c"
reject 4 audit "$c"
printf '%s\n' '(module Bad (export) (import) (axiom a true) (axiom a true))' >"$c"
reject 4 audit "$c"
printf '%s (spec (requires true) (ensures (matches result "%03000d"))) %s\n' "$head" 1 "$tail" >"$c"
reject 4 audit "$c"
printf '%s\n' '(module Private (export) (import) (fn helper (params) u64 (uses) (bounds (stack 8) (heap 0) (steps 8)) (body (return 9))))' >"$c"
"$blade" audit "$c" >"$tmp/view"
printf 'module Private\ntrust Private\n' >"$tmp/private.expected"
cmp "$tmp/view" "$tmp/private.expected"
# One canonical comparison per file and one status/output test per rejection.
printf 'cli checks=%d controls=%d\n' "${#files[@]}" "$controls"
