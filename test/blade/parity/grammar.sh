# Check both CLI grammars, even on the lexical failures. Keep malformed
# text out of *.blade so a repository-wide canonicality check stays useful.
bounds='(bounds (stack 128) (heap 0) (steps 4096))'
spec='(spec (requires (<= n 64)) (ensures (== result n)))'
proof='(proof (show (<= n 64)) (by monotone n))'
wrap() { printf '(module Sys (export run) (import io) %s)' "$1"; }
fn() { wrap "(fn run (params (n u64)) u64 (uses) ${3-$bounds} ${2-} (body ${1-(return n)}))"; }
src=$d/input.blade
# The same syntax vectors exercise the native front end and the CLI. Keep
# the exact input bytes here for both independent grammar interpreters.
if [ -z "$vector_runner" ]; then
    vector_runner=$d/runner
    "$blade" build src/lex.blade src/parse.blade src/std/encoding/io.blade src/std/system/fd_io.blade \
        test/blade/support.blade test/runner/*.blade -o "$vector_runner"
fi
"$vector_runner" grammar_vectors "$d/vectors" >"$d/totals"
read -r good bad <"$d/totals"
[ "$bad" = 141 ] && [ "$good" = 47 ] || fail "syntax vector counts: $bad $good"
checks=$((checks + good * 3))
controls=$((controls + bad * 2))
base=$(fn)
{ printf '%s' "${base% n*} "; "$oracle" r 260 '(not '; printf true; "$oracle" r 264 ')'; } >"$src"
reject 3 "$blade" fmt "$src"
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
    quiet 0 "$d/predict" "$grammar" no "$d/vectors"/invalid-*
    quiet 0 "$d/predict" "$grammar" yes "$d/vectors"/valid-*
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
