#!/bin/sh
# Run grammar rejections through both the CLI and the module entry points.
case $0 in */*) . "${0%/*}/unit_common.sh" ;; *) . ./unit_common.sh ;; esac
expose lex 'Heads keyword'
expose parse 'predict transition'
"$blade" --mode=release src/lex.blade test/blade/check_grammar_table.blade -o "$d/table"
"$d/table" grammar/blade.ebnf src/parse.blade --actions >"$d/chart"
"$blade" --mode=release src/arena.blade "$d/lex.blade" "$d/parse.blade" src/fmt.blade \
    test/blade/support.blade test/blade/frontend_controls.blade -o "$d/front"
limits=$("$d/front" tables <"$d/chart")
case $limits in ''|0*|*[!0-9]*) fail "bad table check count: $limits" ;; esac
printf 'table_and_arena_checks=%s\n' "$limits"

rejected=0
accepted=0
bounds='(bounds (stack 128) (heap 0) (steps 4096))'
spec='(spec (requires (<= n 64)) (ensures (== result n)))'
proof='(proof (show (<= n 64)) (by monotone n))'
mod() { printf '(module Sys (export run) (import io) %s)' "$1"; }
fn() { mod "(fn run (params (n u64)) u64 (uses) ${3-$bounds} ${2-} (body ${1-(return n)}))"; }
reject_file() {
    for mode in fmt core; do
        rc=0
        "$blade" "$mode" "$d/input" >"$d/out" 2>"$d/log" || rc=$?
        [ "$rc" = 3 ] || fail "$mode on rejected input $rejected: expected 3, got $rc"
        [ ! -s "$d/out" ] || fail "output on rejected input $rejected"
    done
    status 3 "$d/front" fmt <"$d/input" >"$d/out"
    rejected=$((rejected+1))
}
bad() { "$@" >"$d/input"; reject_file; }
good() {
    "$@" >"$d/input"
    "$blade" core "$d/input"
    "$blade" fmt "$d/input" >"$d/fmt"
    "$d/front" fmt <"$d/input" >"$d/out"
    [ -s "$d/fmt" ]
    cmp "$d/fmt" "$d/out"
    "$d/front" fmt <"$d/fmt" >"$d/out"
    cmp "$d/fmt" "$d/out"
    accepted=$((accepted+1))
}
# Check parsed declarations, not examples inside string literals. Manifests
# and the assembly backend validate their own nested attribute languages.
attribute_files=0
check_attributes() {
    for path in "$@"; do
        if [ -d "$path" ]; then
            if [ ! -L "$path" ]; then check_attributes "$path"/*; fi
        elif [ -f "$path" ]; then
            case $path in
                *.blade|src/std/catalog)
                    "$d/front" attributes <"$path" || fail "invalid source or metadata: $path"
                    attribute_files=$((attribute_files+1)) ;;
            esac
        fi
    done
}
check_attributes src examples bench grammar test
[ "$attribute_files" -gt 0 ] || fail "no source files checked"
printf 'attribute_files=%d\n' "$attribute_files"
for attr in '(meta note "prose")' '(meta ct true)' '(meta checked-slices true extra)'; do
    mod "$attr" >"$d/input"
    status 4 "$d/front" attributes <"$d/input"
done
for attr in '(meta linear-memory true)' '(meta ct true extra)' '(meta intrinsic typo)'; do
    mod "(fn run (params) u64 $attr $bounds (body (return 0)))" >"$d/input"
    status 4 "$d/front" attributes <"$d/input"
done

# Isolate the bad token on line two to check the exact diagnostic span.
# The formatter accepts any syntactically valid attribute for editing.
attribute_controls=0
attribute_reject() {
    code=$1 reason=$2; shift 2
    status "$code" "$blade" "$@" >"$d/out" 2>"$d/log" || exit $?
    [ ! -s "$d/out" ] && [ ! -e "$d/image" ] && [ ! -e "$d/cert" ] || fail "attribute failure published output"
    grep -Fq "$d/input:2:1" "$d/log" && grep -Fq "$reason" "$d/log" || {
        cat "$d/input" "$d/log" >&2
        fail "missing attribute diagnostic: $reason"
    }
    attribute_controls=$((attribute_controls+1))
}
attr() {
    declaration=$1
    if [ "$declaration" = fn ]; then declaration='(fn main (params) u64'; else declaration=; fi
    printf '(module A (export main) (import) %s (meta %s\n%s)' "$declaration" "$2" "$3" >"$d/input"
    if [ -z "$declaration" ]; then printf ' (fn main (params) u64' >>"$d/input"; fi
    printf ' %s (body (return 0))))\n' "$bounds" >>"$d/input"
    "$blade" fmt "$d/input" >"$d/fmt"
    attribute_reject 4 "$4" check "$d/input"
    attribute_reject 4 "$4" build --cache="$d" "$d/input" -o "$d/image"
    no_output "$d/A.biface"
    no_output "$d/A.bproof"
}
attr module '' 'note "ignored"' 'module attribute'
attr module '' 'ct true' 'module attribute'
attr module '' 'source A "file"' 'manifest or catalog'
attr module '' 'rows (row native x86_64-linux release)' 'requires --manifest'
attr module 'checked-slices true) (meta' 'checked-slices true' 'duplicate module attribute'
attr module 'checked-slices' 'false' 'require true'
attr module 'linear-memory true' 'junk' 'unexpected argument'
attr module 'arm64-linux true' '123' 'optional byte string'
attr fn '' 'checked-slices true' 'function attribute'
attr fn '' 'typo true' 'function attribute'
attr fn 'ct true' 'ct false' 'duplicate ct'
attr fn 'ct true' 'junk' 'intrinsic NAME'
attr fn 'ct false' 'intrinsic sha256-block' 'intrinsic NAME'
attr fn 'ct true intrinsic' 'misspelled' 'unknown intrinsic'
attr fn 'intrinsic (' 'split-lt-u64)' 'unknown intrinsic'
attr fn 'intrinsic sha256-block' 'junk' 'unexpected argument'
attr fn 'stack-fuel 2' 'junk' 'unexpected argument'
for fuel in true 0 5 0x10 0x10000000000000001; do
    attr fn 'stack-fuel' "$fuel" 'integer from 1 to 4'
done
attr fn 'ct' 'yes' 'ct requires true or false'
for command in core inspect audit; do
    attribute_reject 4 'ct requires' "$command" "$d/input"
done
for mode in dev release; do
    attribute_reject 4 'ct requires' "$mode" "$d/input" "$d/image" "$d/cert"
    attribute_reject 4 'ct requires' --mode="$mode" "$d/input" -o "$d/image"
done
attribute_reject 4 'ct requires' build --target=wasm32 "$d/input" -o "$d/image"
attribute_reject 7 'ct requires' build --target=arm64 "$d/input" -o "$d/image"
printf '(module M (export) (import) (meta\nwrong true))\n' >"$d/input"
attribute_reject 4 'expected meta rows' check --manifest "$d/input" --all-rows
printf '(module M (export) (import) (meta rows (row native x86_64-linux release)) (meta\nct true))\n' >"$d/input"
attribute_reject 4 'expected meta source' check --manifest "$d/input" --all-rows
printf '(module M (export) (import) (meta rows (row native x86_64-linux release)) (meta source A "file" true
extra))
' >"$d/input"
attribute_reject 4 'only one predicate' check --manifest "$d/input" --all-rows
printf '(module M (export) (import) (meta arm64 (svc)
true))
' >"$d/input"
attribute_reject 4 'expected an ARM64 instruction' check "$d/input"
printf '(module M (export) (import) (meta arm64 (svc)) (meta
arm64 (svc)))
' >"$d/input"
attribute_reject 4 'duplicate module attribute' check "$d/input"
printf '(module M (export) (import) (fn never (generic T) (params) (slice T) (meta ct\n0) %s (body (return unit))))\n' "$bounds" >"$d/input"
attribute_reject 4 'ct requires' core "$d/input"
mod '(meta checked-slices true) (meta linear-memory true) (meta arm64-linux true "prefix")' >"$d/input"
"$blade" core "$d/input"
for attr in 'ct false' 'ct true' 'stack-fuel 1' 'stack-fuel 0x004' 'ct true intrinsic sha256-block' 'intrinsic split-lt-u64'; do
    mod "(fn run (generic T) (params (x T)) T (meta $attr) $bounds (body (return x)))" >"$d/input"
    "$blade" core "$d/input"
done
printf 'attribute_controls=%d\n' "$attribute_controls"

base=$(fn)
for source in '' ';comment' '()' '(module)' '((module X))' '(opaque A (export a))' \
    '(module X (import) (export) (meta checked-slices true))' '(module X (export) (import))' \
    '(module X (export) (const x u8 1))' '(module X (export (f)) (import))' \
    '(module X (export) (import) prose)' "$base extra" "$base$base" "${base%?}" \
    "$base)" "$base; notes" "// notes
$base" "/* note */$base" '(module X (export a) (import ;bad
) (meta checked-slices true))'; do bad printf %s "$source"; done
for decl in '(axiom)' '(axiom hw)' '(axiom "mmio" true)' '(meta "description")' \
    '(meta checked-slices)' '(type T)' '(const N 0)' '(record X (a u8))' \
    '(struct S (open-record 1) (n u64))' '(struct S (open-record) (open-record) (n u64))' \
    '(struct S (n u64) (open-record))' '(struct S (a u64 0))' '(struct S (layout 8 8) (a u64))' \
    '(struct S (layout 8 8) (inv) (x u64 0))' '(struct S (layout 8 8) (inv true))' \
    '(struct S (layout 8) (a u64 0))' '(enum E u8 (A))' '(enum E u8)' \
    '(type S (slice u32 64))' '(type A (array u8))' '(type S (mut-slice))' \
    '(type V (vec u32 x))' '(type T (ref u8 4))' '(fn f (params) u64 (bounds (stack 8) (steps 1)))' \
    '(fn run (params) u64 (bounds) (uses) (body))'; do bad mod "$decl"; done
for decl in '(meta checked-slices true)' '(const N u64 0)' '(type U u64)' \
    '(struct S (layout 8 8) (x u64 0))' '(enum E u8 (A 0))'; do
    bad mod "$decl (axiom late true)"
done
bad printf %s "${base%?} (axiom late true))"
for slot in "$spec$spec" "$proof$proof" "$proof$spec" '(spec)' '(proof)' \
    '(spec (requires true))' '(spec (requires) (ensures true))' \
    '(spec (ensures true) (requires true))' '(proof (return n))' '(proof (by))' \
    '(body)' '(requires true)' '(invariant true)' '(uses)'; do
    bad fn '(return n)' "$slot"
done
for limit in '(stack x)' '(bounds (steps 1))' '(bounds (heap 0) (stack 1) (steps 10))' \
    '(bounds (stack 0) (heap 0))' '(bounds (stack -1) (heap 0) (steps 1))'; do
    bad fn '(return n)' '' "$limit"
done
for stmt in '(let x)' '(var x)' '(set x 1) (return n)' '(set! 3 n)' '(set! (old n) n)' \
    '(return)' '(return n n)' '(while n)' '(if true (body))' '(when 1 (return n))' \
    '(for i 0 (body))' '(for i 0 n (invariant) (body))' '(call)' '(call 1)' \
    '(proof (by ok))' '(put n i)' '(assert)' '(by)' '(meta ct true)'; do bad fn "$stmt"; done
for expr in 0x 0Xff 0xz 00 012 -2 1abc x-y. a..b x- a--b a# nil '#t' \
    '"unterminated' '"bad\q"' '"raw
line"' '"a"b' '(1 2)' '(+ 1)' '(- n 1 2)' '(not true false)' '(old)' \
    '(or true)' '(len a b)' '(at x)' '(ref a b)' '(= a b)' '(field n 1)' \
    '(true)' '(false)' '(body n)' '(! n)' '(| n)'; do bad fn "(return $expr)"; done
for stmt in 'n n' '(f n) (let x 0)' '(when true (body n))' '(escape)' '(escape n n)'; do
    bad fn "$stmt"
done
# NULs must go straight to the file, never through a shell variable.
for expr in '"\000"' 'a\000'; do
    escaped=$(fn "(return $expr)")
    printf '%b' "$escaped" >"$d/input"
    reject_file
done
[ "$rejected" -eq 129 ] || fail "grammar corpus size: $rejected"

good mod '(struct S (layout 8 8) (inv (< self.x 11) (ok self)) (x u64 0)) (fn run (params (s S)) u64 (bounds (stack 64) (steps 64)) (spec (ensures (== result s.x))) (body (set! s.x E.Zero) (return s.x)))'
good mod '(fn f (params) u64 (body))'
for slot in '' "$spec" "$proof" "$spec$proof"; do
    good fn '(return n)' "$slot"
    good fn '(return n)' "$slot" ''
done
for op in + - '*' / % == '!=' '<' '<=' '>' '>=' '&' '|' '^' '<<' '>>' and or at; do
    good fn "(return ($op n 0x1F))"
done
good fn '(return "a (b); \"ok\"\\\n")'
good mod '(const heap-size u64 0x1000) (type io.byte_slice (slice u8))'
good mod '(axiom clock (monotone ticks))'
good mod '(axiom hw true) (axiom clock (monotone ticks)) (enum Value u32 (Nil 0) (Number 1 u64))'
good mod '(struct S (layout 16 8) (ptr u64 0) (size u64 8))'
good mod '(struct S (open-record) (n u64))'
good mod '(struct S (open-record) (generic T) (n T))'
good mod '(struct S (open-record) (layout 16 8) (ptr u64 0) (size u64 8))'
good mod "(fn run (params (os linux) (a (mut-slice u8))) u64 (uses linux (write a)) $bounds (body (let fd (openat os 0 \"x\" 0 0)) (let p (mmap os 4096)) (let n (read fd a)) (call write 1 a) (call close fd) (call munmap p 4096) (when (== (argc) 1) (body (call exit_group 2))) (return (argv 0))))"
good fn '(var arr (array u8 8)) (var i u64 0) (while (< i n) (invariant (<= i n)) (decreases (- n i)) (body (put arr i 0) (set! i (+ i 1)))) (return i)'
good fn '(var s T) (set! (field s x) n) (assert true) (by simp) (return (f (ref s)))'
good fn '(for i 0 n (body)) (set! (at a 0) 1) (return (foo-bar.baz_2 n))'
for expr in n '(let x n) (+ x 1)' '(f n)' '(op n)' '(escape n)' '(return (escape n n))'; do
    good fn "$expr"
done
[ "$accepted" -eq 47 ] || fail "grammar positive size: $accepted"
printf 'frontend_rejections=%d frontend_positives=%d\n' "$rejected" "$accepted"

nested=true
i=0
while [ "$i" -lt 260 ]; do
    nested="(not $nested)"; i=$((i+1))
    case $i in
        1|128|254) good mod "(const B bool $nested)" ;;
        255) bad mod "(const B bool $nested)" ;;
        260) bad fn "(return $nested)" ;;
    esac
done

# Module/header byte identity under irregular spacing, including form heads.
"$blade" --mode=dev src/lex.blade src/parse.blade src/fmt.blade test/blade/headers.blade -o "$d/headers"
files=0
for f in src/arena.blade src/lex.blade src/parse.blade src/fmt.blade src/check.blade \
    src/mir.blade src/vcgen.blade src/kernel.blade src/solver.blade src/opt.blade \
    src/x64.blade src/elf64.blade src/tval.blade src/main.blade grammar/examples/*.blade; do
    "$d/front" fmt <"$f" >"$d/fmt"
    cmp "$d/fmt" "$f"
    "$d/front" audit <"$f" >"$d/audit"
    "$d/headers" <"$f" >"$d/headers.out"
    [ -s "$d/audit" ]
    cmp "$d/audit" "$d/headers.out"
    "$d/front" vary <"$f" >"$d/varied"
    "$d/front" fmt <"$d/varied" >"$d/fmt"
    cmp "$d/fmt" "$f"
    "$d/front" audit <"$d/varied" >"$d/headers.out"
    cmp "$d/audit" "$d/headers.out"
    "$blade" fmt "$d/varied" >"$d/fmt"
    cmp "$d/fmt" "$f"
    case $f in
        grammar/examples/*)
            "$blade" audit "$f" >"$d/view"
            "$blade" audit "$d/varied" >"$d/other"
            cmp "$d/view" "$d/other" ;;
    esac
    files=$((files+1))
done
[ "$files" -eq 19 ]
printf 'depth_controls=5 frontend_roundtrips=%s\n' "$files"

# The spec survives erasure while the proof and implementation disappear.
fn '(return n)' "$spec" >"$d/only-spec"
fn '(return n)' "$spec$proof" >"$d/proved"
"$blade" audit "$d/only-spec" >"$d/view"
"$blade" audit "$d/proved" >"$d/other"
cmp "$d/view" "$d/other"
"$blade" audit grammar/examples/*.blade >"$d/view"
expect_output 6 grep -c '(fn ' "$d/view"
expect_output 6 grep -c '(spec' "$d/view"
grep -q '(axiom put8 ' "$d/view"
expect_miss 'audit leaked erased terms' grep -Eq '[(](proof|body|invariant)' "$d/view"
# Flat single-action guards stay inline up to 88 columns including closes.
fn '(when x (body (return aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa)))' >"$d/fit88"
"$blade" fmt "$d/fit88" >"$d/fmt"
grep -Fxq '      (when x (body (return aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa))))))' "$d/fmt"
fn '(when x (body (return aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa)))' >"$d/over89"
"$blade" fmt "$d/over89" >"$d/fmt"
grep -Fxq '      (when x' "$d/fmt"
fn '(cond (on ok (body (return 1))) (body (return 2))) (match x (case A v (body (return v))))' >"$d/arms"
"$blade" fmt "$d/arms" >"$d/fmt"
grep -Fxq '        (on ok (body (return 1)))' "$d/fmt"
grep -Fxq '        (case A v (body (return v)))))))' "$d/fmt"
printf 'erasure_checks=9\n'
