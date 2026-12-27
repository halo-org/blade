# Check both CLI grammars, even on the lexical failures. Keep malformed
# text out of *.blade so a repository-wide canonicality check stays useful.
bounds='(bounds (stack 128) (heap 0) (steps 4096))'
spec='(spec (requires (<= n 64)) (ensures (== result n)))'
proof='(proof (show (<= n 64)) (by monotone n))'
wrap() { printf '(module Sys (export run) (import io) %s)' "$1"; }
fn() { wrap "(fn run (params (n u64)) u64 (uses) ${3-$bounds} ${2-} (body ${1-(return n)}))"; }
src=$d/input.blade
good=0 bad=0
invalid() {
    "$@" >"$src"
    cp "$src" "$d/invalid-$bad"
    for cmd in fmt core; do
        reject 3 "$blade" "$cmd" "$src"; [ ! -s "$d/out" ] || fail 'malformed output'
    done
    bad=$((bad+1))
}
valid() {
    "$@" >"$src"; pass 0 "$blade" fmt "$src"
    rm -f "$d/formatted"
    cp "$d/out" "$d/formatted"; pass 0 "$blade" fmt "$d/formatted"; cmp "$d/formatted" "$d/out"
    cp "$src" "$d/valid-$good"
    quiet 0 "$blade" core "$src"; good=$((good+1))
}
base=$(fn)
for text in '' ';comment' '()' '(module)' '((module X))' '(opaque A (export a))' \
    '(module X (import) (export) (meta checked-slices true))' '(module X (export) (import))' \
    '(module X (export) (const x u8 1))' '(module X (export (f)) (import))' \
    '(module X (export) (import) prose)' "$base extra" "$base$base" "${base%?}" "$base)" \
    "$base; notes" "// notes
$base" "/* note */$base" '(module X (export a) (import ;bad
) (meta checked-slices true))'; do invalid printf %s "$text"; done
while IFS= read -r text; do invalid wrap "$text"; done <<'EOF'
(axiom)
(axiom hw)
(axiom "mmio" true)
(meta "description")
(meta checked-slices)
(type T)
(const N 0)
(record X (a u8))
(struct S (a u64 0))
(struct S (layout 8 8) (a u64))
(struct S (layout 8 8) (inv) (x u64 0))
(struct S (layout 8 8) (inv true))
(struct S (layout 8) (a u64 0))
(enum E u8 (A))
(enum E u8)
(type S (slice u32 64))
(type A (array u8))
(type S (mut-slice))
(type V (vec u32 x))
(type T (ref u8 4))
(fn f (params) u64 (bounds (stack 8) (steps 1)))
(fn run (params) u64 (bounds) (uses) (body))
EOF
while IFS= read -r decl; do invalid wrap "$decl (axiom late true)"; done <<'EOF'
(meta checked-slices true)
(const N u64 0)
(type U u64)
(struct S (layout 8 8) (x u64 0))
(enum E u8 (A 0))
EOF
invalid printf %s "${base%?} (axiom late true))"
for slots in "$spec$spec" "$proof$proof" "$proof$spec"; do invalid fn '(return n)' "$slots"; done
while IFS= read -r slots; do invalid fn '(return n)' "$slots"; done <<'EOF'
(spec)
(proof)
(spec (requires true))
(spec (requires) (ensures true))
(spec (ensures true) (requires true))
(proof (return n))
(proof (by))
(body)
(requires true)
(invariant true)
(uses)
EOF
while IFS= read -r bound; do invalid fn '(return n)' '' "$bound"; done <<'EOF'
(stack x)
(bounds (steps 1))
(bounds (heap 0) (stack 1) (steps 10))
(bounds (stack 0) (heap 0))
(bounds (stack -1) (heap 0) (steps 1))
EOF
while IFS= read -r stmt; do invalid fn "$stmt"; done <<'EOF'
(let x)
(var x)
(set x 1) (return n)
n n
(f n) (let x 0)
(when true (body n))
(escape)
(escape n n)
(set! 3 n)
(set! (old n) n)
(return)
(return n n)
(while n)
(if true (body))
(when 1 (return n))
(cond)
(cond (body))
(cond (on true (body)))
(cond (on (body)) (body))
(cond (on true 0 (body)) (body))
(cond (on true (body)) (body) (body))
(on true (body))
(match)
(match n)
(match (case A (body)))
(match n (case (body)))
(match n (case A x y (body)))
(match n (case A x))
(match n (case A (body)) (body))
(case A (body))
(for i 0 (body))
(for i 0 n (invariant) (body))
(call)
(call 1)
(proof (by ok))
(put n i)
(assert)
(by)
(meta ct true)
EOF
while IFS= read -r expr; do
    # %b emits embedded NUL bytes without a shell variable ever storing one.
    escaped=$(fn "(return $expr)")
    invalid printf %b "$escaped"
done <<'EOF'
0x
0Xff
0xz
00
012
-2
1abc
x-y.
a..b
x-
a--b
a#
nil
#t
"unterminated
"bad\\q"
"raw\nline"
"a"b
"\000"
a\000
(1 2)
(+ 1)
(- n 1 2)
(not true false)
(old)
(or true)
(len a b)
(at x)
(ref a b)
(= a b)
(field n 1)
(true)
(false)
(body n)
(! n)
(| n)
EOF
{ printf '%s' "${base% n*} "; "$oracle" r 260 '(not '; printf true; "$oracle" r 264 ')'; } >"$src"
reject 3 "$blade" fmt "$src"
valid wrap '(struct S (layout 8 8) (inv (< self.x 11) (ok self)) (x u64 0)) (fn run (params (s S)) u64 (bounds (stack 64) (steps 64)) (spec (ensures (== result s.x))) (body (set! s.x E.Zero) (return s.x)))'
valid wrap '(fn f (params) u64 (body))'
for slots in '' "$spec" "$proof" "$spec$proof"; do
    valid fn '(return n)' "$slots"
    valid fn '(return n)' "$slots" ''
done
for op in + - '*' / % == '!=' '<' '<=' '>' '>=' '&' '|' '^' '<<' '>>' and or at; do
    valid fn "(return ($op n 0x1F))"
done
valid fn '(return "a (b); \"ok\"\\\n")'
valid wrap '(const heap-size u64 0x1000) (type io.byte_slice (slice u8))'
valid wrap '(axiom clock (monotone ticks))'
valid wrap '(axiom hw true) (axiom clock (monotone ticks)) (enum Value u32 (Nil 0) (Number 1 u64))'
valid wrap '(struct S (layout 16 8) (ptr u64 0) (size u64 8))'
valid wrap "(fn run (params (os linux) (a (mut-slice u8))) u64 (uses linux (write a)) $bounds
    (body (let fd (openat os 0 \"x\" 0 0)) (let p (mmap os 4096))
      (let n (read fd a)) (call write 1 a) (call close fd) (call munmap p 4096)
      (when (== (argc) 1) (body (call exit_group 2))) (return (argv 0))))"
valid fn '(cond (on false (body)) (on (== n 1) (body (return 2))) (body (return 3)))'
valid fn '(match (f n) (case None (body)) (case Some x (body (return x))))'
valid fn '(match n (case A (body (cond (on true (body)) (body)))))'
valid fn '(var arr (array u8 8)) (var i u64 0) (while (< i n) (invariant (<= i n)) (decreases (- n i)) (body (put arr i 0) (set! i (+ i 1)))) (return i)'
valid fn '(var s T) (set! (field s x) n) (assert true) (by simp) (return (f (ref s)))'
valid fn '(for i 0 n (body)) (set! (at a 0) 1) (return (foo-bar.baz_2 n))'
for expr in n '(let x n) (+ x 1)' '(f n)' '(op n)' '(escape n)' '(return (escape n n))'; do
    valid fn "$expr"
done
[ "$bad" = 141 ] && [ "$good" = 47 ] || fail "syntax vector counts: $bad $good"
# Export just the table builder from a private copy. Core omits exactly
# one token (vec), so relax the builder's full-vocabulary count only for it.
while IFS= read -r line; do
    case $line in
        '  (export main)') line='  (export Symbol Choice Grammar Machine scan contents label generate)' ;;
        '  (struct '*) line="$line (open-record)" ;;
        '  (fn main '*) printf ')\n'; break;;
        *'(call demand (== total BadToken) 4)'*)
            line='      (call demand (or (== total BadToken) (and (equal (argv 1) "grammar/blade_core.ebnf") (== (+ 1 total) BadToken))) 4)' ;;
    esac
    printf '%s\n' "$line"
done <test/blade/check_grammar_table.blade >"$d/table.blade"
quiet 0 "$blade" --mode=release src/lex.blade "$d/table.blade" "$suite/recognize.blade" -o "$d/predict"
while IFS= read -r line; do
    printf '%s\n' "${line%' | "(vec" type integer ")"'}"
done <grammar/blade.ebnf >"$d/projected"
cmp "$d/projected" grammar/blade_core.ebnf
for grammar in grammar/blade.ebnf grammar/blade_core.ebnf; do
    productions=$(grep -c '::=' "$grammar")
    [ "$productions" -le 45 ] || fail "production budget: $grammar"
    quiet 0 "$d/predict" "$grammar" no "$d"/invalid-*
    quiet 0 "$d/predict" "$grammar" yes "$d"/valid-*
    for path in grammar/examples/*.blade; do
        case $grammar:$path in *_core.ebnf:*/sha256.blade) ok=no;; *) ok=yes;; esac
        quiet 0 "$d/predict" "$grammar" "$ok" "$path"
    done
done
printf %s "$base" >"$src"; pass 0 "$blade" fmt "$src"
expect_miss 'fmt passed noncanonical text through' cmp -s "$src" "$d/out"
# Insert three newlines at every token gap, check exact blank-line slots.
text=$(fn '(when true (body (assert true) (for i 0 n (body (assert true))))) (for i 0 n (body (assert true))) (while false (body (assert true))) (return n)' "$spec$proof")
text="${text%%(fn*}(axiom hw true) (meta checked-slices true) (fn${text#*(fn}"
while [ -n "$text" ]; do
    printf '%s\n\n\n' "${text%% *}"
    case $text in *' '*) text=${text#* };; *) break;; esac
done >"$src"
pass 0 "$blade" fmt "$src"
prev=first slots= nested=no
while IFS= read -r line; do
    if [ -z "$prev" ]; then
        case $line in
            '  (axiom '*|'  (meta '*|'  (fn '*|'    (body'|'      (while '*|'      (return '*) head=${line#*(}; slots="$slots ${head%% *}";;
            *) fail "unexpected blank line before: $line";;
        esac
    fi
    if [ "$prev" = '      (when true' ] && [ "$line" = '        (body' ]; then nested=yes; fi
    prev=$line
done <"$d/out"
[ "$slots" = ' axiom meta fn body while return' ] && [ "$nested" = yes ] && [ -n "$prev" ] || fail 'blank lines'
files=0
for path in grammar/examples/*.blade; do
    files=$((files+1)); "$oracle" j <"$path" >"$src"
    pass 0 "$blade" fmt "$src"; cmp "$path" "$d/out"
    rm -f "$d/formatted"
    cp "$d/out" "$d/formatted"; pass 0 "$blade" fmt "$d/formatted"; cmp "$path" "$d/out"
    for cmd in core check; do
        for input in "$path" "$src"; do
            case $path in
                */sha256.blade) reject 4 "$blade" "$cmd" "$input"; [ ! -s "$d/out" ];;
                *) quiet 0 "$blade" "$cmd" "$input";;
            esac
        done
    done
    rm -f "$d/audit"
    pass 0 "$blade" audit "$path"; cp "$d/out" "$d/audit"
    pass 0 "$blade" audit "$src"; cmp "$d/audit" "$d/out"
done
[ "$files" = 5 ]
pass 0 "$blade" audit grammar/examples/*.blade
expect_output 6 grep -Fc '(fn ' "$d/out"
expect_output 6 grep -Fc '(spec' "$d/out"
grep -q -F '(axiom put8 ' "$d/out"
for part in '(proof' '(body' '(invariant'; do
    expect_miss "audit leaked $part" grep -Fq "$part" "$d/out"
done
rm -f "$d/audit"
fn '(return n)' "$spec" >"$src"; pass 0 "$blade" audit "$src"; cp "$d/out" "$d/audit"
fn '(return n)' "$spec$proof" >"$src"; pass 0 "$blade" audit "$src"; cmp "$d/audit" "$d/out"

. "$suite/examples.sh"
