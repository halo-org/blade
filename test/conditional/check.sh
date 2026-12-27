#!/bin/sh
# Select providers before opening any of them. Work on copies so even
# cached runs and damaged inactive sources leave the examples untouched.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; *) cd ../.. ;; esac
b=${1:-build}/blade_rel
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' 0
trap 'exit 1' HUP INT TERM
d="$tmp/portable example"
mkdir "$d"
cp test/conditional/*.blade "$d/"
m=$d/platforms.blade
checks=0 controls=0
assert() {
    "$@" || { printf 'manifest assertion failed: %s\n' "$*" >&2; exit 1; }
    checks=$((checks+1))
}
reject() {
    reason=$1 rc=0
    shift
    "$b" "$@" >"$tmp/out" 2>"$tmp/err" || rc=$?
    if [ "$rc" -eq 0 ] || [ "$rc" -gt 100 ] || ! grep -Fq "$reason" "$tmp/err"; then
        printf 'expected rejection (%s), got %s: %s\n' "$reason" "$rc" "$*" >&2
        cat "$tmp/err" >&2
        exit 1
    fi
    controls=$((controls+1))
}

"$b" check --manifest "$m" --all-targets
"$b" audit --manifest "$m" --all-rows >"$tmp/all"
assert test "$(grep -c '^row ' "$tmp/all")" -eq 5
assert grep -q '^row fast x86_64-linux release cpu avx2 flag simd$' "$tmp/all"
: >"$tmp/separate"
for row in local native fast arm web; do
    "$b" audit --manifest "$m" --row "$row" >>"$tmp/separate"
    "$b" audit --status --manifest "$m" --row "$row" >"$tmp/view"
    assert grep -q '^export fn Sys.send$' "$tmp/view"
    case $row in
        arm) want=Sys.arm64_write; exclude='Linux|web_buffer' ;;
        web) want=Sys.web_buffer; exclude='Linux|arm64_write' ;;
        *) want=Linux.sys_write; exclude='arm64_write|web_buffer' ;;
    esac
    assert grep -q "^trust App .*$want" "$tmp/view"
    assert test "$(grep -Ec "$exclude" "$tmp/view")" -eq 0
done
assert cmp "$tmp/all" "$tmp/separate"
"$b" audit --manifest "$m" --target wasm32 >"$tmp/target"
"$b" audit --manifest "$m" --row web >"$tmp/web"
assert cmp "$tmp/target" "$tmp/web"
status=0
"$b" audit --strict --manifest "$m" --all-targets >"$tmp/all" 2>"$tmp/reason" || status=$?
assert test "$status" -eq 6
assert test "$(grep -Fc "error[E006]: unproved exported 'ensures' clause" "$tmp/reason")" -eq 1
assert grep -Fq "$d/io.blade:11:10" "$tmp/reason"
assert test "$(grep -c '^proved_clauses=' "$tmp/all")" -eq 5

reject 'unknown row' check --manifest "$m" --row unknown
reject 'ambiguous target' audit --manifest "$m" --target x86_64-linux
reject 'selector arguments' check --manifest "$m" --row web --all-targets
reject 'unsupported manifest build target' build --manifest "$m" --row web -o "$d/bin"
reject 'unsupported manifest build target' --mode=release --manifest "$m" --row arm -o "$d/bin"
reject 'invalid selector' build --manifest "$m" --all-targets -o "$d/bin"
reject 'release row' build --manifest "$m" --row local -o "$d/bin"
reject 'mode conflicts' --mode=dev --manifest "$m" --row native -o "$d/bin"
reject 'output overwrites input' build --manifest "$m" --row native -o "$d/sys_arm.blade"
assert test ! -f "$d/bin"

printf 'portable\n' >"$tmp/want"
for mode in dev release build; do
    case $mode in
        dev) action=--mode=dev; row=local ;;
        release) action=--mode=release; row=fast ;;
        build) action=build; row=native ;;
    esac
    "$b" "$action" --manifest "$m" --row "$row" -o "$d/plain"
    "$b" "$action" --cache --manifest "$m" --row "$row" -o "$d/bin" 2>"$tmp/cache"
    assert test "$(grep -c '^cache miss:' "$tmp/cache")" -eq 4
    assert cmp "$d/plain" "$d/bin"
    "$d/bin" >"$tmp/rendered"
    assert cmp "$tmp/want" "$tmp/rendered"
done
"$b" verify "$d/bin"
"$b" --cache build --manifest "$m" --row native -o "$d/prefix" 2>"$tmp/cache"
assert test "$(grep -c '^cache hit:' "$tmp/cache")" -eq 4
assert cmp "$d/bin" "$d/prefix"
assert test ! -f "$d/sys_web.blade.biface"
assert test ! -f "$d/sys_arm.blade.bproof"
for suffix in biface bproof; do cp "$d/app.blade.$suffix" "$tmp/$suffix"; done
# Same native inputs and output, different row and feature assumptions.
for spec in native:hit fast:miss fast:hit native:miss; do
    "$b" build --cache --manifest "$m" --row "${spec%:*}" -o "$d/bin" 2>"$tmp/cache"
    assert test "$(grep -c "^cache ${spec#*:}:" "$tmp/cache")" -eq 4
    assert cmp "$d/plain" "$d/bin"
    for suffix in biface bproof; do
        case $spec in
            native:*) assert cmp "$tmp/$suffix" "$d/app.blade.$suffix" ;;
            fast:*) if cmp -s "$tmp/$suffix" "$d/app.blade.$suffix"; then exit 1; fi
                    checks=$((checks+1)) ;;
        esac
    done
done
printf 'broken' >"$d/app.blade.bproof"
reject 'Invalid cache pair' build --cache --manifest "$m" --row native -o "$d/bin"
cp "$tmp/bproof" "$d/app.blade.bproof"

# An inactive provider can be missing or broken. The active build, proof
# stream and audit must all stay isolated until the affected row is read.
rm "$d/sys_web.blade"
"$b" build --cache --manifest "$m" --row native -o "$d/bin" 2>"$tmp/cache"
assert test "$(grep -c '^cache hit:' "$tmp/cache")" -eq 4
assert cmp "$d/plain" "$d/bin"
reject 'sys_web.blade' check --manifest "$m" --all-targets
printf '(module Bad (' >"$d/sys_web.blade"
"$b" audit --manifest "$m" --row arm >"$tmp/arm"
assert grep -q 'Sys.arm64_write' "$tmp/arm"
reject 'sys_web.blade' audit --manifest "$m" --all-rows
printf '%s\n' '(module Sys (export send) (import) (fn send (params) u64 (bounds (stack 32) (steps 32)) (spec (ensures (== result 0))) (body (return 0))))' >"$d/sys_web.blade"
reject 'Core check failed: send' check --manifest "$m" --all-targets
cp test/conditional/sys_web.blade "$d/"

# Keep the selected name fixed and change only its CPU/flag assumptions.
# A row label alone cannot identify the proof stream.
cat >"$d/base.blade" <<'BASE'
(module Base (export n) (import) (const n u64 7))
BASE
printf '%s\n' '(module Entry (export main) (import Base) (fn main (params) u64 (bounds (stack 32) (steps 64)) (body (return n))))' >"$d/entry.blade"
cp "$d/base.blade" "$d/other.blade"
for features in '' '(cpu avx2)' '(cpu avx2) (flag simd)'; do
    printf '(module P (export) (import) (meta rows (row same x86_64-linux release %s)) (meta source Entry "entry.blade" true) (meta source Base "base.blade" true))\n' "$features" >"$m"
    "$b" --mode=release --cache --manifest "$m" --row same -o "$d/bin" 2>"$tmp/cache"
    assert test "$(grep -c '^cache miss:' "$tmp/cache")" -eq 2
done
printf '%s\n' '(module P (export) (import) (meta rows (row same x86_64-linux release (cpu avx2) (flag simd))) (meta source Entry "entry.blade" true) (meta source Base "other.blade" true))' >"$m"
"$b" --mode=release --cache --manifest "$m" --row same -o "$d/bin" 2>"$tmp/cache"
assert test "$(grep -c '^cache miss:' "$tmp/cache")" -eq 2

rows='(row normal x86_64-linux dev) (row fast x86_64-linux release (cpu avx2) (flag simd))'
base='(meta source Base "base.blade" true)'
entry='(meta source Entry "entry.blade" true)'
plan() { printf '(module P (export) (import) (meta rows %s) %s)\n' "$1" "$2" >"$m"; }
bad() { plan "$rows" "$2"; reject "$1" check --manifest "$m" --row normal; }
plan "$rows" '(meta source Base "base.blade" (and (flag simd) (cpu avx2))) (meta source Base "other.blade" (not (and (flag simd) (cpu avx2))))'
"$b" check --manifest "$m" --all-rows
"$b" audit --manifest "$m" --row fast >"$tmp/fast"
assert grep -q '^source Base .*base.blade$' "$tmp/fast"
printf '%s\n' '(module Base (export n) (import) (const n u64 8))' >"$d/other.blade"
reject 'Incompatible provider exports' check --manifest "$m" --all-rows
assert grep -Fxq "  = expected signature from $d/other.blade" "$tmp/err"
assert grep -Fxq "  = found signature in $d/base.blade" "$tmp/err"
assert grep -Fxq '    (const n u64 8)' "$tmp/err"
assert grep -Fxq '    (const n u64 7)' "$tmp/err"
assert test "$(grep -Fxc '                 ^' "$tmp/err")" -eq 2
printf '(module Base (export) (import) (const n u64 7))\n' >"$d/other.blade"
reject 'Incompatible provider exports' audit --manifest "$m" --all-rows
assert grep -Fxq '    <end of exports>' "$tmp/err"
interface() {
    printf '(module Base (export %s) (import) (fn %s (params (x %s)) u64 (bounds (stack 64) (steps 128)) (spec (ensures (%s result x))) (body (return x))))\n' "$1" "$1" "$2" "$3"
}
interface echo u64 matches >"$d/other.blade"
different() {
    interface "$@" >"$d/base.blade"
    reject 'Incompatible provider exports' check --manifest "$m" --all-targets
    assert grep -Fq '(fn echo (params (x u64)) u64 (spec (ensures (matches result x)))' "$tmp/err"
    assert grep -Fq "(fn $1 (params (x $2)) u64 (spec (ensures ($3 result x)))" "$tmp/err"
}
different send u64 matches
different echo u32 matches
different echo u64 related
for file in base other; do
    printf '(module Base (export n) (import) (const n (slice u8) "%2048s"))\n' "$file" >"$d/$file.blade"
done
reject 'Incompatible provider exports' check --manifest "$m" --all-rows
assert grep -Fq -- "--> $d/base.blade:1:9" "$tmp/err"
printf '(module Base (export n) (import) (const n u64 7))\n' >"$d/base.blade"
bad 'ambiguous provider' "$base (meta source Base \"other.blade\" true)"
assert grep -Fq "normal: $d/base.blade and $d/other.blade" "$tmp/err"
bad 'duplicate source path' "$base $base"
bad 'error[E004]: missing provider for imported module' "$entry"
bad 'cyclic manifest' '(meta source P "platforms.blade" true)'
bad 'module name mismatch' '(meta source NotBase "base.blade" true)'
bad 'expected meta source' "$base (meta rows $rows)"
bad 'undeclared flag' '(meta source Base "base.blade" (or true (flag typo)))'
bad 'invalid predicate' '(meta source Base "base.blade" (or true (target obsolete)))'
plan "$rows" '(meta source Base "base.blade" (and true true true))'
"$b" check --manifest "$m" --row normal
bad 'undeclared flag' '(meta source Base "base.blade" (or true true (flag typo)))'
bad 'Invalid manifest' '(meta source Base "base.blade" (and true))'
bad 'Invalid manifest' '(meta source Base "base.blade" (not true true))'
bad 'invalid predicate' '(meta source Base "base.blade" (arbitrary x))'
plan "$rows" "$base (meta source Unused \"unused.blade\" (not true))"
reject 'uncovered source' check --manifest "$m" --all-targets
eight=
for name in a b c d e f g h; do eight="$eight (row $name x86_64-linux trace)"; done
plan "$eight" "$base $entry"
"$b" check --manifest "$m" --all-rows
"$b" --mode=trace --manifest "$m" --row h -o "$d/trace"
status=0
"$d/trace" 2>"$tmp/trace" || status=$?
assert test "$status" -eq 7
plan "$eight (row ninth x86_64-linux trace)" "$base"
reject 'too many rows' check --manifest "$m" --all-rows
plan '(row a x86_64-linux dev (flag same) (flag same))' "$base"
reject 'duplicate row feature' check --manifest "$m" --row a
plan "$rows $rows" "$base"
reject 'duplicate row' check --manifest "$m" --row fast
plan '(row bad wasm32 release (cpu avx2))' "$base"
reject 'invalid flag or CPU' check --manifest "$m" --row bad
plan '(row web wasm32 release)' '(meta source Linux "linux.blade" true)'
reject 'unavailable on wasm32' check --manifest "$m" --row web
printf '%s\n' '(module Base (export n) (import Entry) (const n u64 1))' >"$d/base.blade"
bad 'Cyclic module imports' "$base $entry"
printf '%s\n' '(module Base (export) (import) (meta rows (row a wasm32 release)) (meta source P "platforms.blade" true))' >"$d/base.blade"
bad 'Nested or cyclic manifest' "$base"
printf 'manifest_checks=%s manifest_controls=%s\n' "$checks" "$controls"
