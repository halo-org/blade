# Repeat the same CLI checks on *every* compiler, not only the fixed point.
app="$d/app with spaces.blade" lib=$d/pair.blade other=$d/other.blade
image=$d/product cert=$d/product.btv
demo() {
    printf '(module Demo (export main) (import) %s (fn main (params) u64 %s (bounds (stack 64) (steps 64)) (body (return %s))))\n' "${2-}" "${3-}" "$1" >"$app"
}
no_image() { [ ! -e "$image" ] && [ ! -e "$cert" ] || fail 'unexpected publication'; }
verified_cases() {
    while IFS='|' read -r expr rc result; do
        demo "$expr"; rm -f "$image" "$cert"
        if [ "$rc" = 0 ]; then
            quiet 0 "$@"
            quiet 0 "$oracle" c "$image" "$cert"
            quiet "$result" "$image"
        else
            reject "$rc" "$@"; no_image
        fi
    done <<'EOF'
42|0|42
(+ 3 6)|0|9
missing|4|
(/ 3 0)|6|
(+ 18446744073709551615 1)|6|
EOF
}
compile() {
    rm -f "$image"; quiet 0 "$compiler" "--mode=$mode" "$@" -o "$image"
    [ -x "$image" ] || fail "non-executable product: $compiler"
}
denied() {
    rc=$1; shift; rm -f "$image"
    reject "$rc" "$compiler" "--mode=$mode" "$@" -o "$image"; no_image
}
pair_lib() {
    cat <<EOF
(module $1 (export Pair make) (import)
  (struct Pair (open-record) (layout 16 8) $inv (left u64 0) (right u64 8))
  (fn make (params (x u64)) Pair $uses (bounds (stack 64) $heap (steps 64))
    (body (return (Pair x $2)))))
EOF
}
pair_app() {
    cat >"$app" <<EOF
(module App (export main) (import $1)
  (fn main (params) u64 (uses linux) (bounds (stack 64) (heap 0) (steps 64))
    (body (let p (make 12)) (let a (mmap 8))
      (put a 1 $right) (return (+ $left (at a (argc)))))))
EOF
}
dotted() {
    cat >"$app" <<EOF
(module Demo (export main) (import)
  (struct S (layout 8 8) (inv (<= self.$1 10)) (x u64 0))
  (fn main (params) u64 (bounds (stack 256) (steps 128))
    (body (var r S) (set! r.x 5) (let r.x 7) (return (+ r.x (field r x))))))
EOF
}
module_cases() {
    left='(field p left)' right='(field p right)' inv= uses='(uses)' heap='(heap 0)'
    pair_app PairLib
    for n in 3 37; do
        pair_lib PairLib "$n" >"$lib"; compile "$app" "$lib"
        quiet $((12+n)) "$image"; rejected 255 "$image" x x x x x x x
        rm -f "$d/pair-$n"
        cp "$image" "$d/pair-$n"
    done
    expect_miss 'ignored lib' cmp -s "$d/pair-3" "$d/pair-37"
    left=p.left right=p.right inv='(inv (> self.left 0))' uses= heap=
    pair_app PairLib; pair_lib PairLib 37 >"$lib"
    compile "$app" "$lib"; cmp "$image" "$d/pair-37"
    denied 4 "$app"; denied 3 "$app" "$lib" "$app"
    rm -f "$d/before"
    cp "$app" "$d/before"
    reject 1 "$compiler" "--mode=$mode" "$app" "$lib" -o "$app"; cmp "$app" "$d/before"
    reject 1 "$compiler" "--mode=$mode" "$lib" "$app" --out "$image"; no_image
    pair_lib Other 37 >"$other"; pair_app 'PairLib Other'
    denied 11 "$app" "$lib" "$other"; denied 11 "$app" "$other" "$lib"
    while IFS='|' read -r rc expr; do demo "$expr"; denied "$rc" "$app" "$lib"; done <<'EOF'
6|(/ 1 0)
6|(- 0 1)
6|(>> 1 64)
6|(+ 18446744073709551615 1)
34|(argc 2)
12|missing
21|true
3|(+ 1)
EOF
    demo Answer.Yes '(enum Answer u64 (Yes 42))'; compile "$app"; quiet 42 "$image"
    dotted x; compile --nonfunc "$app"; quiet 12 "$image"
    dotted unknown; denied 42 "$app"
    demo '(len (mmap 8))' '' '(uses linux)'; denied 52 --nonfunc "$app"
    demo 9; printf '(module Bad (export) (import) (struct Bad (layout 8 8) (x u64 4)))' >"$lib"
    denied 6 "$app" "$lib"
}
for compiler in "$d/blade0" "$d/blade1" "$d/blade2" "$d/blade_rel" "$d/blade_rel2"; do
    for mode in dev release; do
        verified_cases "$compiler" "$mode" "$app" "$image" "$cert"
        module_cases
    done
done
# Stack displacement boundaries, signed and unsigned loads, immediates,
# boolean short-circuiting and typed views of the same little-endian buffer.
params= copies= args= i=1
: >"$d/exprs"
while [ "$i" -le 18 ]; do
    params="$params (p$i u64)"; copies="$copies (var x$i u64 p$i)"; args="$args $i"
    printf '(== x%s %s)\n' "$i" "$i" >>"$d/exprs"; i=$((i+1))
done
cat >>"$d/exprs" <<'EOF'
(== (+ x1 127) 128)
(== (- x5 4) 1)
(== (* x3 42) 126)
(== (& x7 5) 5)
(== (| x5 2) 7)
(== (^ x7 5) 2)
(> x2 1)
(>= x2 2)
(<= x3 3)
(!= x1 2)
(== (+ x1 128) 129)
(== (+ x1 255) 256)
(== (+ x1 4294967295) 4294967296)
(< a 0)
(<= b 0)
(== (+ c 2) 1)
(== d 65535)
(== a b)
(== b c)
(== (+ x1 c) 0)
(== (+ x1 d) 65536)
(and (< a x1) (and (>= x2 x1) (== x1 p1)))
(not (or (not (== x18 p18)) (or (> a b) (!= p17 x17))))
(or (and false (== (at "a" (argc)) 0)) (not false))
(and (or true (== (at "a" (argc)) 0)) (not (and true false)))
(== (len buf) 4)
(== (at buf 3) 65535)
(== (at (view-as u32 buf) 1) 4294901760)
(== (at (view-as u64 buf) 0) 18446462598732840960)
EOF
{
    cat <<EOF
(module Operands (export main) (import)
  (fn test (params $params) u64 (uses) (bounds (stack 512) (heap 0) (steps 4096))
    (body $copies (var a i8 255) (var b i16 65535) (var c i32 4294967295)
          (var d u16 65535) (var buf (array u16 4)) (put buf 3 d)
EOF
    i=1
    while IFS= read -r expr; do
        printf '      (when (not %s) (body (return %s)))\n' "$expr" "$i"; i=$((i+1))
    done <"$d/exprs"
    cat <<EOF
      (return 0)))
  (fn main (params) u64 (uses) (bounds (stack 1024) (heap 0) (steps 8192))
    (body (return (test $args)))))
EOF
} >"$app"
compiler=$blade; mode=dev; compile "$app"; quiet 0 "$image"; dev_size=$(wc -c <"$image")
mode=release; compile "$app"; quiet 0 "$image"
release_size=$(wc -c <"$image")
[ "$release_size" -lt "$dev_size" ] || fail 'release operands did not shrink'
for expr in '(/ 8 (- (argc) 1))' '(>> 1 (+ 63 (argc)))'; do
    demo "$expr"; compile "$app"; rejected 255 "$image"
done
# Fault injection: replace only a private copy, preserve module order and
# require both modes to refuse publication after a replay failure.
mutant() {
    target=$1; set --
    for path in src/*.blade; do
        if [ "$path" = "src/$target" ]; then path=$d/$target; fi
        set -- "$@" "$path"
    done
    compiler=$d/altered; rm -f "$compiler"
    quiet 0 "$d/blade1" --mode=dev "$@" -o "$compiler"
    expect_miss 'mutation had no effect' cmp -s "$compiler" "$d/blade1"
}
armed=no
while IFS= read -r line; do
    case $line in *'(fn verify') armed=yes;; esac
    case $armed:$line in yes:*'(body') line="$line (return false)"; armed=done;; esac
    printf '%s\n' "$line"
done <src/kernel.blade >"$d/kernel.blade"
[ "$armed" = done ]; mutant kernel.blade
for mode in dev release; do denied 6 src/*.blade; done
demo '(at "abc" 1)'
while IFS='|' read -r old new; do
    changed=0
    while IFS= read -r line; do
        case $line in *"$old"*) line="${line%%"$old"*}$new${line#*"$old"}"; changed=$((changed+1));; esac
        printf '%s\n' "$line"
    done <src/direct.blade >"$d/direct.blade"
    [ "$changed" = 1 ] || fail "expected one $old"
    mutant direct.blade
    for mode in dev release; do denied 8 "$app"; done
done <<'EOF'
0xd139485a9148|0xc139485a9148
(branch o 0xe8) 153|(branch o 0xe8) 154
(call le o 0xc357 2)|(call le o 0xc356 2)
EOF
