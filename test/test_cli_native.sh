#!/bin/bash
# No arguments: cold bootstrap. Pass an existing bootstrap directory to reuse it.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/.." ;; *) cd .. ;; esac
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
D=${1:-$tmp/build}
if [[ $# == 0 ]]; then ./bootstrap.sh "$D"; fi
blade=$D/blade_rel
cmp "$D/blade1" "$D/blade2"
cmp "$blade" "$D/blade_rel2"

controls=0
reject() {
    local status=$1 rc=0
    shift
    local cmd=("$blade")
    if [[ $1 == gate ]]; then shift; cmd=(./check.sh --built "$D"); fi
    "${cmd[@]}" "$@" >"$tmp/out" 2>"$tmp/error" || rc=$?
    if [[ $rc != "$status" || -s $tmp/out ]]; then
        printf 'expected rc=%d, no output; got rc=%d for %s\n' "$status" "$rc" "$*" >&2
        exit 1
    fi
    controls=$((controls + 1))
}

shopt -s globstar nullglob
files=(src/**/*.blade bench/blade/**/*.blade grammar/examples/*.blade examples/**/*.blade)
fixtures=(test/**/*.blade)
core=()
vectors=0
# Some fixtures deliberately lack export contracts. All sources must
# still round-trip byte for byte through both native compiler stages.
for file in "${files[@]}" "${fixtures[@]}"; do
    "$blade" fmt "$file" >"$tmp/fmt"
    cmp "$file" "$tmp/fmt"
    "$D/blade1" fmt "$file" >"$tmp/dev"
    cmp "$tmp/dev" "$tmp/fmt"
done
batch() {
    local sub=$1 i=0; shift
    while ((i < $#)); do "$blade" "$sub" "${@:i+1:60}"; i=$((i+60)); done
}
# The ordered accumulation fixture, like simd_dot, requires full S1.
for file in "${fixtures[@]}"; do
    if [[ $file == test/blade/loop_check.blade ]]; then
        reject 4 check "$file"
        reject 4 core "$file"
        vectors=$((vectors+1))
    else
        core+=("$file")
    fi
done
for file in "${files[@]}"; do
    "$blade" audit "$file" >"$tmp/view"
    grep -q '^module ' "$tmp/view"
    grep -q '^trust ' "$tmp/view"
    case $file in
        bench/blade/simd_dot.blade|bench/blade/lib/load8.blade|bench/blade/lib/splat8.blade|grammar/examples/sha256.blade)
            reject 4 check "$file"
            reject 4 core "$file"
            vectors=$((vectors+1)) ;;
        *) core+=("$file") ;;
    esac
done
[[ ${#files[@]} -ge 58 && ${#fixtures[@]} -ge 39 && $vectors == 5 ]]
batch check "${core[@]}"
batch core "${core[@]}"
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
count=$((${#files[@]} + ${#fixtures[@]}))
printf 'native_files=%d core_files=%d full_s1_only=%d audit_files=%d\n' \
    "$count" "$((count - vectors))" "$vectors" "${#files[@]}"
printf 'compact (lines words bytes): '; wc -lwc <"$tmp/all"

# Closed developer sets reject unknown imports and noncanonical bytes.
./check.sh --built "$D" >"$tmp/public"
grep -Eq '^trust Main .*Arena[.]mmap' "$tmp/public"
./check.sh --built "$D" --full --external std --external vec grammar/examples >"$tmp/view"
grep -Fq 'trust Elf64 Elf64.put8' "$tmp/view"
reject 1 gate --full --external std grammar/examples
reject 1 gate src/lex.blade src/lex.blade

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
# Even syntactically valid whitespace changes are not canonical.
formatted=$(<"$tmp/fmt")
printf '%s' "$formatted" >"$tmp/changed"
reject 1 gate --external Mid "$tmp/changed"
printf '%s\n ' "$formatted" >"$tmp/changed"
reject 1 gate --external Mid "$tmp/changed"
printf '%s\r\n' "${formatted//$'\n'/$'\r\n'}" >"$tmp/changed"
reject 1 gate --external Mid "$tmp/changed"
for prefix in '; prose' '// prose' '/* prose */'; do
    printf '%s\n%s\n' "$prefix" "$formatted" >"$tmp/bad"
    reject 3 fmt "$tmp/bad"
done
# Omitting defaults must preserve the audit and must not skip post checks.
compact='(module App (export run) (import Mid) (fn run (params (x u64)) u64 (bounds (stack 32) (steps 8))'
printf '%s (spec (ensures (== result x))) (proof (by trust Device.io)) %s\n' "$compact" "$tail" >"$c"
"$blade" audit "$c" "$a" "$b" >"$tmp/compact"
cmp "$tmp/view" "$tmp/compact"
printf '%s (spec (ensures true)) %s\n' "$compact" "$tail" >"$c"
reject 4 audit "$a" "$b" "$c"
printf '%s\n' '(module Bad (export S) (import) (struct S (layout 8 8) (inv (< self.missing 3)) (x u64 0)))' >"$c"
reject 4 audit "$c"
# An omitted precondition means true, not permission to assume the post.
compact='(module C (export main) (import) (fn main (params) u64 (bounds (stack 64) (steps 64))'
printf '%s %s\n' "$compact" '(spec (ensures (== result 2))) (body (return 1))))' >"$c"
reject 6 --mode=release "$c" -o "$tmp/impossible"
[[ ! -e $tmp/impossible ]]
# Move the module close after an otherwise well-formed, canonical late axiom.
printf '%s\n' "${formatted%?}" >"$tmp/late"
printf '\n  (axiom hidden true))\n' >>"$tmp/late"
reject 3 check "$tmp/late"
reject 3 audit "$a" "$tmp/late"
reject 3 fmt "$tmp/late"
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
for clause in '' "$spec (proof (by axiom.ghost))" '(spec (requires false) (ensures (== result x)))' \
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
# No implicit exemption for a tiny body or an explicit waiver.
printf '%s %s\n' "${head/ct false/audit-waiver \"reason\"}" "$tail" >"$c"
reject 4 audit "$c"
printf '%s %s %s\n' "${head/(uses)/(uses (trust ghost))}" "$spec" "$tail" >"$c"
reject 4 audit "$c"
large=
for ((i=0; i<80; i++)); do large+=' (> result x)'; done
printf '%s (spec (requires true) (ensures%s)) %s\n' "$head" "$large" "$tail" >"$c"
reject 4 audit "$c"
# One canonical comparison per file and one status/output test per rejection.
printf 'cli checks=%d controls=%d\n' "$count" "$controls"
