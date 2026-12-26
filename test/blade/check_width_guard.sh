#!/bin/sh
# Check source operand order and constant folding in the frame emitter.
case $0 in
    */*) . "${0%/*}/unit_common.sh" ;;
    *) . ./unit_common.sh ;;
esac
checks=0
while read -r rc ty expr; do
    cat >"$d/probe" <<BLADE
(module Widths
  (export main)
  (import)
  (const Wide u64 1)
  (const Limit u32 127)
  (fn f (params (x $ty) (a u32) (b u64) (n u64) (t bool)) u64
    (bounds (stack 1024) (steps 65535))
    (body (let v $expr) (return 0)))
  (fn main (params) u64 (bounds (stack 2048) (steps 999999))
    (body (return (f 1 2 3 4 false)))))
BLADE
    for cc in "$bin/blade1" "$blade"; do
        for mode in build --mode=dev --mode=release --mode=trace; do
            out=$d/image$checks
            actual=0
            "$cc" "$mode" "$d/probe" -o "$out" >"$d/log" 2>&1 || actual=$?
            if [ "$actual" != "$rc" ]; then
                cat "$d/log" >&2
                fail "$cc $mode: $expr expected status $rc, got $actual"
            fi
            if [ "$rc" = 0 ]; then
                case $mode in build|--mode=release) "$cc" verify "$out" ;; esac
                "$out"
            else
                [ ! -e "$out" ] || fail "published: $expr"
                grep -Fq 'error[E028]: narrow integer operand, use explicit cast' "$d/log" ||
                    fail "missing narrowing diagnostic: $expr"
            fi
            checks=$((checks+1))
        done
    done
done <<'CASES'
28 u8 (+ x b)
28 u8 (+ a b)
28 u8 (* a b)
28 u8 (- a b)
28 u8 (% a b)
28 u8 (/ a b)
28 u8 (^ a b)
28 u8 (| a b)
28 u8 (& a b)
28 u8 (| a (<< b 32))
28 u8 (| a (<< (u64 a) 32))
28 u8 (+ x 256)
28 u8 (^ 256 x)
28 u8 (+ 256 x)
28 u8 (+ a 0x100000000)
28 u8 (- 0x100000000 a)
28 u8 (+ a Wide)
28 u8 (+ a (select t 0x100000000 1))
28 u8 (+ x (select t 2 300))
28 u8 (+ x (^ 123 256))
28 u8 (+ a (len "bytes"))
28 u8 (+ x (u16 1))
28 u8 (<< 0x100000000 a)
28 u8 (>> 0x100000000 a)
28 u8 (+ x (+ 1 2))
28 u8 (+ x (i16 0))
28 i8 (+ x Limit)
0 u8 (+ b x)
0 u8 (+ b a)
0 u8 (+ a x)
0 u8 (+ a 0xffffffff)
0 u8 (+ 255 x)
0 u8 (+ x (select t 255 1))
0 u8 (u64 (+ x 255))
0 u8 (+ (u64 a) b)
0 u8 (+ a (u32 b))
0 u8 (<< x n)
0 u8 (>> x n)
0 u8 (== a b)
0 u8 (< x a)
0 u8 (+ a (i32 7))
0 u8 (+ (i8 x) 127)
0 u8 (+ x (^ 0x36 0x5c))
CASES

# Exercise both halves of a packed value, then independently test that
# the certificate path and validator don't drop a nonzero upper half.
cat >"$d/pack" <<'BLADE'
(module Pack (export main) (import)
  (fn pair (params (lo u32) (hi u32)) u64
    (bounds (stack 256) (steps 128))
    (body (return (| (u64 lo) (<< (u64 hi) 32)))))
  (fn main (params) u64 (bounds (stack 512) (steps 512))
    (body (assert (== (pair 0x89abcdef 0xfedcba98) 0xfedcba9889abcdef))
          (return 0))))
BLADE
cat >"$d/literal" <<'BLADE'
(module Lit (export main) (import)
  (fn main (params) u64 (uses) (bounds (stack 64) (heap 0) (steps 64))
    (body (return (>> 4294967296 32)))))
BLADE
for cc in "$bin/blade1" "$blade"; do
    for mode in dev release; do
        out=$d/wide$checks
        "$cc" --mode="$mode" "$d/pack" -o "$out"
        "$out"
        "$cc" "$mode" "$d/literal" "$out.lit" "$out.btv"
        [ -s "$out.btv" ] || fail 'missing literal certificate'
        status 1 "$out.lit"
        checks=$((checks+2))
    done
done
./test/blade/check_tval_units.sh "$bin"
echo "width_checks=$checks"
