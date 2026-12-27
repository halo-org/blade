#!/bin/sh
# Stage twice and link the resulting renderer without Sexpr or the generator.
export CDPATH=
. "${0%/*}/unit_common.sh"
. test/blade/check_common.sh
src=test/integration/html_template
html=src/std/encoding/html.blade
lex=src/std/encoding/sexpr.blade
tpl=$src/page.html.sexp
gen=$d/htmlgen
page=$d/page.blade
demo=$src/page_demo.blade

for f in "$src"/*.blade; do
    "$blade" fmt "$f" >"$d/formatted"
    cmp "$f" "$d/formatted"
done
./check.sh --built "$bin" "$lex" "$html" "$src/gen_core.blade" "$src/htmlgen.blade" >"$d/audit"
grep -q '^pure HtmlGen .* HtmlGen.generate$' "$d/audit"
printf '%s' '<div class="page"><div class="header"><h1>&lt;Hello&gt;</h1></div><div class="story"><p>Hello &amp; welcome!</p><hr><a href="https://example.org/?a=1&amp;b=2" title="&lt;Hello&gt;">Read &amp; learn</a></div></div>' >"$d/expected"

images=0
for mode in --mode=dev build; do
    cc=$blade
    if [ "$mode" = --mode=dev ]; then cc=$bin/blade1; fi
    rm -f "$gen" "$d/demo" "$d/trials"
    "$cc" "$mode" --nonfunc --invariants "$lex" "$html" "$src/gen_core.blade" "$src/htmlgen.blade" -o "$gen"
    verify_both 0 "$gen"
    "$gen" <"$tpl" >"$d/raw"
    "$cc" fmt "$d/raw" >"$page"
    cmp "$page" "$src/page.blade"
    if [ "$mode" = --mode=dev ]; then cp "$d/raw" "$d/first"; else cmp "$d/raw" "$d/first"; fi
    "$cc" "$mode" --nonfunc --invariants "$html" "$page" "$demo" -o "$d/demo"
    verify_both 0 "$d/demo"
    "$d/demo" >"$d/actual"
    cmp "$d/actual" "$d/expected"
    "$cc" "$mode" --nonfunc --invariants "$html" "$page" "$src/check_page.blade" -o "$d/trials"
    verify_both 0 "$d/trials"
    "$d/trials"
    images=$((images+3))
done
"$src/stage.sh" "$bin" "$gen" "$tpl" "$demo" >"$d/canonical"
cmp "$d/canonical" "$page"
"$blade" audit --status "$html" "$page" >"$d/audit"
grep -q '^pure Tpl_page .* Tpl_page.render-page$' "$d/audit"
"$gen" "$tpl" --map >"$d/map"
grep -Fxq '0 44 67' "$d/map"
grep -Fxq '15 250 251' "$d/map"
rows=$(wc -l <"$d/map") || exit $?
[ "$rows" -eq 16 ]

# Lower each bound in the generated code alone. Check the failing tier and
# diagnostic rather than accepting an arbitrary compiler failure.
compile_short() {
    "$1" "$2" --nonfunc --invariants "$html" "$d/short.blade" "$demo" -o "$d/$3"
}
check_rejection() {
    [ ! -e "$d/rejected" ] || fail "$1 published rejected image for $fn $key"
    grep -Fq "$msg" "$d/err" || fail "wrong $1 rejection for $fn $key"
}
budgets=0
for fn in pass-page render-page; do
    for key in stack steps; do
        lower_bound "$fn" "$key" <"$page" >"$d/short.blade"
        # Dev leaves the native stack check to the explicit verifiers.
        if [ "$key" = stack ]; then
            rc=8 msg='CFG peak requires'
            compile_short "$bin/blade1" --mode=dev "$fn"
            [ -s "$d/$fn" ] || fail "missing Dev image for $fn"
            verify_both 8 "$d/$fn" 2>"$d/err"
        else
            rc=53 msg="steps budget: $fn"
            status "$rc" compile_short "$bin/blade1" --mode=dev rejected 2>"$d/err"
        fi
        check_rejection Dev
        status "$rc" compile_short "$blade" build rejected 2>"$d/err"
        check_rejection build
        budgets=$((budgets+2))
    done
done

# Typed Hiccup notation and hygienic ordinal bindings. Markup and apparent
# compiler forms in strings are data. Check actual rendered bytes.
cat >"$d/card.sexp" <<'TPL'
; whitespace and comments are not tokens
(template card ((w (slice u8)) (attrs (slice u8)) (out (slice u8)) (arg0 (slice u8)))
  (div ((class "card")) (h1 (text w))
    (a ((href attrs) (title out)) (text arg0))
    (br) (text "\"\\\n(call write 1 \"x\")")))
TPL
cat >"$d/caller.blade" <<'CALLER'
(module Caller (export main) (import Tpl_card Html)
  (fn main (params) u64 (uses linux) (bounds (stack 4096) (heap 0) (steps 300000000))
    (spec (ensures (card result)))
    (body (var dst (array u8 256))
      (let r (render-card dst "<Go>" "/?a&b" "\"&" "Read"))
      (assert (== r.status HtmlStatus.Ok))
      (return (u64 (!= (write 1 (window dst 0 r.used)) r.used))))))
CALLER
"$src/stage.sh" "$bin" "$gen" "$d/card.sexp" "$d/caller.blade" >"$d/card.blade"
"$blade" build --nonfunc --invariants "$html" "$d/card.blade" "$d/caller.blade" -o "$d/card"
verify_both 0 "$d/card"
"$d/card" >"$d/card-output"
printf '%s\n%s' '<div class="card"><h1>&lt;Go&gt;</h1><a href="/?a&amp;b" title="&quot;&amp;">Read</a><br>"\' '(call write 1 "x")</div>' >"$d/card-want"
cmp "$d/card-output" "$d/card-want"
images=$((images+1))

rejections=0
bad() {
    printf '%s\n' "$2" >"$d/bad.sexp"
    got=0
    "$gen" "$d/bad.sexp" >"$d/partial" 2>"$d/err" || got=$?
    if [ "$got" != "$1" ] || [ -s "$d/partial" ]; then
        cat "$d/err" >&2
        fail "template expected $1, got $got: $2"
    fi
    grep -Fq "HT00$1 [" "$d/err" || fail "missing HT00$1 diagnostic: $2"
    grep -Fq '^' "$d/err" || fail "missing source marker for HT00$1"
    rejections=$((rejections+1))
}
bad 1 '(template card (params) (p "bad\t"))'
bad 1 '(template card (params)
  (p "bad\r"))'
grep -Fq ':2:10: HT001 [33,35) unsupported escape' "$d/err"
bad 1 '(template card (params) (p "bad\q"))'
grep -Fq 'SexprKind 7' "$d/err"
bad 1 '(template card (params) (p)'
bad 1 '(template card (params) (p)) )'
bad 2 '(template card (params) (div)) (extra)'
bad 2 '(template card (params) (p "a" (@ (title "b"))))'
bad 2 '(template card (params a) (div (slot a a)))'
bad 2 '(template card ((name u32)) (p (text name)))'
bad 3 '(template card.evil (params) (p))'
bad 3 '(template card (params a a) (p (slot a)))'
grep -Fq 'first byte 23' "$d/err"
bad 3 '(template card (params a) (p))'
bad 3 '(template card (params) (p (slot x)))'
bad 4 '(template card (params) (raw "<script>"))'
bad 4 '(template card (params) (script "alert(1)"))'
bad 4 '(template card (params) (a "missing href"))'
bad 4 '(template card (params) (img (@ (src "test"))))'
bad 4 '(template card (params) (p (@ (onclick "go()"))))'
bad 4 '(template card (params) (p (@ (class "x") (class "y"))))'
bad 4 '(template card (params x) (input (@ (type (slot x)))))'
bad 5 '(template card (params) (a (@ (href "JaVaScRiPt:alert(1)"))))'
bad 5 '(template card (params) (img (@ (src "//a") (alt ""))))'
bad 6 '(template card (params) (hr "child"))'
bad 6 '(template card (params) (p (div)))'
bad 6 '(template card (params) (a (@ (href "x")) (a (@ (href "x")))))'
bad 7 '(template card (params a b c d e f g h i j k l m n o p q) (div))'
bad 7 '(template card (params) (p (@ (a "") (b "") (c "") (d "") (e "") (f "") (g "") (h "") (i ""))))'
long_text=$(printf '%4097s' x)
bad 7 "(template card (params) (p \"$long_text\"))"
large_input=$(printf '%16384s' x)
bad 7 "$large_input"

# The event count includes generated closes. A void child occupies no stack
# slot, even at the deepest legal point.
children= open= close= i=0
while [ "$i" -lt 254 ]; do
    children="$children \"\""
    if [ "$i" -lt 32 ]; then open="$open(div "; close="$close)"; fi
    i=$((i+1))
done
printf '(template page (params) (p%s))' "$children" >"$d/many.sexp"
"$gen" <"$d/many.sexp" >"$d/many.blade"
"$blade" check "$html" "$d/many.blade"
bad 7 "(template page (params) (p$children \"\"))"
grep -Fq 'events 257' "$d/err"
printf '(template deep (params) %s(hr)%s)' "$open" "$close" >"$d/deep.sexp"
"$gen" <"$d/deep.sexp" >"$d/deep.blade"
"$blade" check "$html" "$d/deep.blade"
bad 7 "(template deep (params) $open(div)$close)"
grep -Fq 'element depth 33' "$d/err"

# The driver retains compiler diagnostics and maps operations by ordinal.
status 8 "$src/stage.sh" "$bin" "$gen" "$tpl" "$d/caller.blade" >"$d/partial" 2>"$d/err"
[ ! -s "$d/partial" ]
grep -Fq 'HT008 renderer rejected at check' "$d/err"
grep -Fq "imported module 'Tpl_card' was not provided" "$d/err"
grep -Fq 'operation 15 from bytes [250,251)' "$d/err"
status 9 "$gen" "$d/missing" >"$d/partial"
[ ! -s "$d/partial" ]
printf 'html_template_images=%d html_template_trials=%d html_template_rejections=%d html_template_budgets=%d\n' \
    "$images" "$((517*2))" "$((rejections+2))" "$budgets"
