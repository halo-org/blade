# Expected outcome 0 = clean, 1 = static rejection, 2 = failing VC site.
count=0
rejections=0
array='(a (slice u32)) (i u64)'
mut='(a (mut-slice u32)) (i u64)'
contract='(spec (requires (< x 100)) (ensures (> result x)))'
loop() {
    printf '(var i u64 0) (while (< i 10) (invariant (%s i 10)) %s (body (set! i (+ i %d)))) (return i)' \
        "$1" "${3-(decreases (- 10 i))}" "$2"
}
# body, parameters, result, effects, contract, stack, steps, heap, name
fn() {
    printf '(fn %s (params %s) %s (uses %s) (bounds (stack %s) (heap %s) (steps %s)) %s (body %s))' \
        "${9-f}" "${2-(x u32)}" "${3-u32}" "${4-}" "${6-128}" "${8-0}" "${7-10000}" "${5-}" "$1"
}
fixture() {
    printf '(module T (export f) (import) %s %s)' "${4-}" "$3" >"$d/input"
    "$blade" fmt "$d/input" >"$d/canon"
    status "$1" "$d/middle" "$2" <"$d/canon"
    status "$1" "$d/boot-middle" <"$d/input"
    count=$((count+1))
    if [ "$1" = 1 ]; then rejections=$((rejections+1)); fi
}
ok() { rc=$1; kinds=$2; shift 2; decl=$(fn "$@"); fixture "$rc" "$kinds" "$decl"; }
bad() { ok 1 '' "$@"; }
ok 0 '' '(return x)'
decl=$(fn '(return (/ x C))')
fixture 0 3 "$decl" '(const C u32 9)'
ok 0 9 '(return x)' '(x u32)' u32 '' '(spec (requires true) (ensures (== result (old x))))'
ok 2 1 '(return (+ x 1))'
ok 0 19 '(return (+ x 1))' '(x u32)' u32 '' "$contract"
ok 2 9 '(return x)' '(x u32)' u32 '' "$contract"
ok 2 3 '(return (/ 10 x))'
ok 0 3 '(return (% x 5))'
ok 2 31 '(return (/ x y))' '(x i8) (y i8)' i8
ok 2 41 '(return (<< x 32))'
ok 0 4 '(return (>> x 31))'
ok 2 2 '(return (at a i))' "$array" u32 '(read a)'
ok 0 29 '(return (at a i))' "$array" u32 '(read a)' '(spec (requires (< i (len a))) (ensures true))'
ok 2 2 '(put a i 7) (return 0)' "$mut" u32 '(write a)'
ok 2 : '(assert (!= x 0)) (return x)'
ok 0 9 '(var y u32 x) (when (< x 5) (body (set! y 5))) (return y)' '(x u32)' u32 '' '(spec (requires true) (ensures (>= result 5)))'
ok 0 3 '(var y u32 x) (if (== x 0) (body (set! y 2)) (body (set! y 1))) (return (/ 100 y))'
ok 0 3 '(return (or (== x 0) (== (/ x x) 1)))' '(x u32)' bool
ok 0 3 '(return (and (!= x 0) (== (/ x x) 1)))' '(x u32)' bool
body=$(loop '<=' 1)
ok 0 561781 "$body" '(x u32)' u64
body=$(loop '<' 1)
ok 2 561781 "$body" '(x u32)' u64
body=$(loop '<=' 0)
ok 2 561781 "$body" '(x u32)' u64
ok 0 119 '(var y u64 0) (for i 0 10 (body (set! y (+ y i)))) (return y)' '(x u32)' u64 '' '(spec (requires true) (ensures (== result 45)))'
identity=$(fn '(return x)' '(x u32)' u32 '' '' 8 8 0 id)
decl=$(fn '(return (id x))')
fixture 0 '' "$decl" "$identity"
ok 0 '' '(var v u32 0) (when true (body (let r (ref v)))) (set! v x) (return v)'
ok 2 2 '(let b (move a)) (return (at b i))' "$mut" u32 '(read a)'
decl=$(fn '(return (+ 1 2))')
fixture 0 1 "$decl" '(struct Pair (layout 8 4) (inv (<= self.a (field self b))) (a u32 0) (b u32 4))'
ok 0 '' '(return 0xffffffffffffffff)' '(x u32)' u64
[ "$count" -eq 28 ]
for body in '(return unknown)' '(return true)' '(let z 2) (let z 3) (return x)' \
    '(return (+ x true))' '(let v x) (set! v x) (return v)' \
    '(var v u32 0) (let r (ref v)) (set! v x) (return v)' \
    '(var v u32 x) (let r (borrow_mut v)) (return v)' \
    '(var v u32 x) (let r (ref v)) (let q (borrow_mut v)) (return x)' \
    '(return (ref x))' '(return 4294967296)' '(return 18446744073709551616)' \
    '(when true (body (let y 3))) (return y)' '(return (bad x))'; do bad "$body"; done
bad '(return x)' '(x u32)' u32 '' '' 3
decl=$(fn '(return x)')
fixture 1 '' "$decl" '(const C u8 256)'
bad '(return x)' '(x u32)' u32 '' '(spec (requires (== result x)) (ensures true))'
bad '(for i i 4 (body)) (return x)'
bad '(return x)' '(x u32)' u32 '' '' 128 10000 8
bad '(return x)' '(x u32)' u32 '' '' 128 1
decl=$(fn '(return x)')
fixture 1 '' "$decl" '(struct S (layout 8 8) (inv (< self.typo 1)) (x u64 0))'
body=$(loop '<=' 1)
bad "$body" '(x u32)' u64 '' '' 128 100
body=$(loop '<=' 1 '')
bad "$body" '(x u32)' u64
bad '(return (at a i))' "$array"
bad '(put a i 1) (return 0)' "$mut" u32 '(read a)'
bad '(put a i 1) (return 0)' "$array" u32 '(write a)'
bad '(let b (move a)) (return (at a i))' "$mut" u32 '(write a)'
bad '(let b (ref a)) (put a i 1) (return 0)' "$mut" u32 '(write a)'
both=$(fn '(return 0)' '(a (mut-slice u32)) (b (mut-slice u32))' u32 '(write a b)' '' 32 8 0 both)
decl=$(fn '(return (both a a))' "$mut" u32 '(write a)')
fixture 1 '' "$decl" "$both"
decl=$(fn '(return (id true))')
fixture 1 '' "$decl" "$identity"
for fields in '(a u32 0) (b u32 0)' '(a u32 1)' '(a u32 8)' '(a u32 0) (a u32 4)'; do
    decl=$(fn '(return x)')
    fixture 1 '' "$decl" "(struct Pair (layout 8 4) $fields)"
done
# Check enforces the attribute boundary without relying on CLI preflight.
fixture 1 '' "$(fn '(return x)')" '(meta ct true)'
for attr in 'ct maybe' 'ct false extra' 'stack-fuel 0' 'intrinsic fake'; do
    fixture 1 '' "(fn f (params (x u32)) u32 (meta $attr) (bounds (stack 128) (steps 64)) (body (return x)))"
done
[ "$rejections" -eq 38 ]
printf 'middle_pipelines=%d middle_rejections=%d boot_middle_matches=%d\n' "$((count-rejections))" "$rejections" "$count"
