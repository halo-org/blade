# Mutate one ghost at a time, then all at once and finally real code.
# The string literal deliberately contains apparent annotation heads.
ghost() {
    case $mutation in
        "$1"|all)
            case $1 in
                by) printf "replacement 99";;
                *) printf "(unbound replacement (probe-%s 99))" "$1";;
            esac;;
        *) printf %s "$2";;
    esac
}
boot_image() {
    rm -f "$d/native"
    quiet 0 "$vm" boot/boot.lisp "$@" -o "$d/native"
    "$oracle" e 1 <"$d/native" >"$d/want"; cmp "$d/native" "$d/want"
}
# A tag-only enum is stored inline. Neither conversion to an integer nor
# assignment to a byte may observe the address of that temporary.
cat >"$d/tag.blade" <<'EOF'
(module Tags (export main) (import)
  (enum Flag u8 (Start 7) (Stop 251))
  (fn main (params) u64 (bounds (stack 256) (steps 64))
    (body
      (var flag Flag Flag.Start)
      (var byte u8 Flag.Stop)
      (when (!= (u64 flag) 7) (body (return 1)))
      (when (!= (cast u64 Flag.Stop) 251) (body (return 2)))
      (return byte))))
EOF
boot_image "$d/tag.blade"; quiet 251 "$d/native"

for mutation in base proof spec meta inv invariant decreases assert by all code; do
    add=40; if [ "$mutation" = code ]; then add=39; fi
    ghost_meta=$(ghost meta true)
    ghost_inv=$(ghost inv '(<= self.x 42)')
    ghost_spec=$(ghost spec '(== result 42)')
    ghost_proof=$(ghost proof 'true')
    ghost_invariant=$(ghost invariant '(<= b.x 42)')
    ghost_decreases=$(ghost decreases '(- 42 b.x)')
    ghost_assert=$(ghost assert '(== b.x 42)')
    ghost_by=$(ghost by 'simp')
    cat >"$d/ghost.blade" <<EOF
(module Ghost (export main) (import)
  (meta checked-slices $ghost_meta)
  (struct Box (layout 8 8) (inv $ghost_inv) (x u64 0))
  (fn main (params) u64 (bounds (stack 256) (steps 100))
    (spec (ensures $ghost_spec))
    (proof (show $ghost_proof) (by simp))
    (body
      (let text "(proof) (spec hello)") (var b Box (Box $add))
      (while (< b.x 42) (invariant $ghost_invariant)
        (decreases $ghost_decreases)
        (body (set! b.x (+ b.x 1))))
      (assert $ghost_assert) (by $ghost_by)
      (return b.x))))
EOF
    pass 0 "$blade" fmt "$d/ghost.blade"
    boot_image "$d/ghost.blade"; quiet 42 "$d/native"
    case $mutation in
        base) cp "$d/native" "$d/base";;
        code) expect_miss 'runtime change erased' cmp -s "$d/base" "$d/native";;
        *) cmp "$d/base" "$d/native" || fail "ghost retained: $mutation";;
    esac
done
while IFS= read -r expr; do
    cat >"$d/guard.blade" <<EOF
(module Guard (export main) (import)
  (fn main (params) u64 (uses) (bounds (stack 256) (heap 0) (steps 100))
    (body (var a (array u8 2)) (return $expr))))
EOF
    boot_image "$d/guard.blade"; rejected 255 "$d/native"
done <<'EOF'
(at a 2)
(at a (- 0 1))
(len (window a 1 2))
(/ 1 0)
(<< 1 64)
(% (i64 0x8000000000000000) (- 0 1))
(len (argv 1))
EOF
while IFS='|' read -r message source; do
    printf %s "$source" >"$d/wrong.blade"; rm -f "$d/native"
    reject 1 "$vm" boot/boot.lisp "$d/wrong.blade" -o "$d/native"
    grep -F -q "$message" "$d/err" || { cat "$d/err" >&2; fail "$message"; }
    [ ! -e "$d/native" ] || fail 'boot published rejected input'
done <<'EOF'
invalid syntax|(
invalid syntax|(module Bad (export) (import) "unterminated)
expected module|(not-module X (export) (import))
missing main|(module X (export) (import))
duplicate module|(module X (export) (import)) (module X (export) (import))
duplicate declaration|(module X (export) (import) (const x u64 1) (const x u64 2))
unknown declaration|(module X (export main) (import) (fn main (params) u64 (body (return missing))))
main arity|(module X (export main) (import) (fn main (params (a u64) (b u64) (c u64)) u64 (body (return 0))))
expected body|(module X (export main) (import) (fn main (params) u64 (return 0)))
EOF
# Cross the signed-byte limits on frame displacements (both directions),
# argument cleanup and literals. The local at -128 still fits disp8.
cat >"$d/edges.blade" <<'EOF'
(module Edges
  (export main)
  (import)

  (struct Record (layout 130 2)
    (byte i8 127)
    (half i16 128))

  (fn probe
    (params
      (a u64)
      (b u64)
      (c u64)
      (d u64)
      (e u64)
      (f u64)
      (g u64)
      (h u64)
      (i u64)
      (j u64)
      (k u64)
      (l u64)
      (m u64)
      (n u64)
      (o u64)
      (p u64)) u64
    (bounds (stack 512) (steps 256))

    (body
      (var pad (array u8 120))
      (let low a)
      (var high u32 (u32 b))
      (put pad 119 (u8 p))
      (when (!= low 127) (body (return 1)))
      (when (!= high 128) (body (return 2)))
      (when (>= (i32 (- 0 1)) 0) (body (return 3)))
      (var r Record)
      (set! r.byte (i8 255))
      (set! r.half (i16 32768))
      (when (or (!= r.byte (i64 (- 0 1))) (!= r.half (i64 (- 0 32768))))
        (body
          (return 4)))
      (return (+ c (at pad 119)))))

  (fn main (params) u64
    (bounds (stack 4096) (steps 4096))

    (body
      (return (probe 127 128 23 0 0 0 0 0 0 0 0 0 0 0 0 19)))))
EOF
boot_image "$d/edges.blade"; quiet 42 "$d/native"
boot_image test/boot/features.blade
many_args() {
    while [ "$#" -lt 31 ]; do set -- "$@" arg; done
    quiet 71 "$d/native" "$@"
}
many_args
boot_image test/boot/quicksort.blade test/boot/sort.blade
for n in 0 1 2 7 64 127 256; do
    for pattern in ascending uniform shuffled; do
        rm -f "$d/want"
        case $pattern in
            ascending) "$oracle" a "$n" >"$d/in"; cp "$d/in" "$d/want";;
            uniform) "$oracle" b "$n" 42 >"$d/in"; cp "$d/in" "$d/want";;
            shuffled) "$oracle" u "$n" >"$d/in"; "$oracle" s "$n" >"$d/want";;
        esac
        pass 0 "$d/native" <"$d/in"; cmp "$d/want" "$d/out"
    done
done
boot_image test/boot/sha256.blade
while read -r pattern n digest; do
    "$oracle" "$pattern" "$n" >"$d/in"; hex_text "$digest" >"$d/want"
    pass 0 "$d/native" <"$d/in"; cmp "$d/want" "$d/out"
done <<'EOF'
a 32 630dcd2966c4336691125448bbb25b4ff412a49c732db2c8abc1b8581bd710dd
u 55 c43db60cbecfe86a951135fbe0bb118ab7f41db67e27766a4d3144c2f86932b2
EOF
"$oracle" b 56 0 >"$d/in"; rejected 1 "$d/native" <"$d/in"
