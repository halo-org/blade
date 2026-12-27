#!/bin/sh
case $0 in */*) . "${0%/*}/unit_common.sh" ;; *) . ./unit_common.sh ;; esac
set -f
checks=0 controls=0

for style in auto explicit; do
    if [ "$style" = auto ]; then
        envelope='(t T) (choice Option) (xs (slice u16)) (counter (ref T))'
        fields='(inv (< self.x 10)) (x u8) (y u64) (z (array u16 4)) (q u32)'
        flat='(x u8) (y u32) (z u8)'
        sum='(+ (u64 t.x) t.y (at t.z 2) t.q)'
        small='(+ (u32 t.x) t.y t.z)'
        product='(* 2 2 3)'
        value='(or false false true (skip 0))'
        branch='(and d true false (skip 0))'
        result='(+ a b (& 3 6 7) (| 1 2 4) (^ 1 2 7))'
        logic='(or false true false)'
        guard='(and d true false)'
        proved='(^ (& 255 3 6) (| 1 2 4) 1 (+ 0 0 0) (* 0 0 0))'
    else
        envelope='(layout 96 8) (t T 0) (choice Option 32) (xs (slice u16) 72) (counter (ref T) 88)'
        fields='(layout 32 8) (inv (< self.x 10)) (x u8 0) (y u64 8) (z (array u16 4) 16) (q u32 24)'
        flat='(layout 12 4) (x u8 0) (y u32 4) (z u8 8)'
        sum='(+ (+ (+ (u64 t.x) t.y) (at t.z 2)) t.q)'
        small='(+ (+ (u32 t.x) t.y) t.z)'
        product='(* (* 2 2) 3)'
        value='(or (or (or false false) true) (skip 0))'
        branch='(and (and (and d true) false) (skip 0))'
        result='(+ (+ (+ (+ a b) (& (& 3 6) 7)) (| (| 1 2) 4)) (^ (^ 1 2) 7))'
        logic='(or (or false true) false)'
        guard='(and (and d true) false)'
        proved='(^ (^ (^ (^ (& (& 255 3) 6) (| (| 1 2) 4)) 1) (+ (+ 0 0) 0)) (* (* 0 0) 0))'
    fi
    cat >"$d/native.$style" <<EOF
(module X (export main) (import)
  (struct Envelope $envelope)
  (enum Option u16 (None 0) (Some 1 T))
  (struct Wire (layout 32 8) (tag u8 0) (code u64 16))
  (struct T $fields)
  (fn skip (params (n u64)) bool (uses linux) (bounds (stack 256) (steps 512))
    (body (call exit-group 99) (return true)))
  (fn main (params) u64 (uses linux) (bounds (stack 1024) (steps 65536))
    (body
      (var t T) (var envelope Envelope) (var w Wire)
      (set! w.code 3) (set! t.x 2) (set! t.y w.code) (put t.z 2 4) (set! t.q 5)
      (let a $sum) (let b $product) (let d $value)
      (when $branch (body (return 255)))
      (return $result))))
EOF
    cat >"$d/flat.$style" <<EOF
(module X (export run) (import)
  (struct T $flat)
  (fn skip (params (n u32)) bool (bounds (stack 128) (steps 512)) (body (return true)))
  (fn run (params (t (ref T)) (m u32) (s u32)) u32 (uses (write t))
    (bounds (stack 1024) (steps 65536))
    (body
      (set! t.x (u8 2)) (set! t.y 9) (set! t.z (u8 3))
      (let a $small) (let b $product) (let d $value)
      (when $branch (body (return 255)))
      (return $result))))
EOF
    cat >"$d/mir.$style" <<EOF
(module X (export main) (import) (struct T $flat)
  (fn main (params) u64 (bounds (stack 1024) (steps 65536))
    (body (let d $logic) (when $guard (body (return 7))) (return $proved))))
EOF
    "$blade" fmt "$d/native.$style" >"$d/first"
    "$blade" fmt "$d/first" >"$d/second"
    cmp "$d/first" "$d/second"
    "$blade" core "$d/first"
    grep -Fq "$sum" "$d/first"
    grep -Fq '(code u64 16)' "$d/first"
    if [ "$style" = auto ]; then
        grep -Fxq '  (struct T' "$d/first"
        grep -Fxq '    (z (array u16 4))' "$d/first"
    fi
    checks=$((checks + 1))
done

cat >"$d/public" <<'EOF'
(module X (export T f) (import)
  (struct T (inv (< (+ self.x 1 2) 10)) (x u8) (y u64))
  (fn f (params (x u64)) u64 (bounds (stack 256) (steps 65536))
    (spec (ensures (== result (^ x 1 2 3))))
    (body (return (^ x 1 2 3)))))
EOF
"$blade" audit "$d/public" >"$d/view"
grep -Fxq '(struct T (inv (< (+ self.x 1 2) 10)) (x u8) (y u64))' "$d/view"
grep -Fq '(ensures (== result (^ x 1 2 3)))' "$d/view"
checks=$((checks + 2))

pair() {
    source=$1; shift
    for style in auto explicit; do
        fresh_build "$d/$style" "$@" "$d/$source.$style"
    done
    cmp "$d/auto" "$d/explicit"
    checks=$((checks + 1))
}
for mode in build --mode=dev --mode=release --mode=trace boot; do
    if [ "$mode" = boot ]; then
        pair native "$bin/lisp0" boot/boot.lisp
        chmod +x "$d/auto"
    else
        pair native "$blade" "$mode"
        if [ "$mode" = build ]; then verify_both 0 "$d/auto"; fi
    fi
    status 39 "$d/auto"
    checks=$((checks + 1))
done
for target in wasm32 arm64; do
    pair flat "$blade" build "--target=$target"
done
for mode in dev release; do
    for style in auto explicit; do
        clear_output "$d/$style"
        clear_output "$d/$style.btv"
        "$blade" "$mode" "$d/mir.$style" "$d/$style" "$d/$style.btv"
        for file in "$d/$style" "$d/$style.btv"; do
            [ -f "$file" ] && [ -s "$file" ] && [ ! -L "$file" ] || fail "missing $file"
        done
        status 4 "$d/$style"
    done
    cmp "$d/auto" "$d/explicit"
    cmp "$d/auto.btv" "$d/explicit.btv"
    checks=$((checks + 2))
done

reject() {
    code=$1 reason=$2; shift 2
    clear_output "$d/rejected"
    expect_status "$code" "$@" "$d/bad" -o "$d/rejected" >"$d/out" 2>"$d/log" &&
        no_output "$d/rejected" && grep -Fq "$reason" "$d/log" || {
        cat "$d/bad" "$d/out" "$d/log" >&2
        exit 1
    }
    controls=$((controls + 1))
}
for fields in '(layout 16 4) (x u64 0)' '(layout 16 8) (x u64 1)' \
              '(layout 16 8) (x u64 0) (x u64 8)' '(layout 16 8) (x u64 0) (y u64 0)' \
              '(layout 18 8) (x u64 0)' '(layout 16 3) (x u64 0)' \
              '(x u8) (x u16)' '(x (array u64 8193))'; do
    cat >"$d/bad" <<EOF
(module X (export main) (import) (struct S $fields)
  (fn main (params) u64 (bounds (stack 128) (steps 512)) (body (return 0))))
EOF
    reject 42 E042 "$blade" build
    case $fields in
        *'(x u64 8)'*|'(x u8)'*) reason='duplicate field' ;;
        *'(y u64 0)'*) reason='overlapping fields' ;;
        '(layout 18'*) reason='bad size' ;;
        '(layout 16 3)'*) reason='bad struct alignment' ;;
        '(x (array'*) reason='bad struct size' ;;
        *) reason='bad alignment' ;;
    esac
    reject 1 "$reason" "$bin/lisp0" boot/boot.lisp
done
for op in + '*' '&' '|' '^'; do
    cat >"$d/bad" <<EOF
(module X (export main) (import)
  (fn f (params (a u32) (b u64)) u64 (bounds (stack 512) (steps 65536))
    (body (let tmp ($op a 1 b)) (return 1)))
  (fn main (params) u64 (bounds (stack 1024) (steps 131072)) (body (return (f 2 3)))))
EOF
    for mode in build --mode=release --mode=dev --mode=trace; do
        reject 28 E028 "$blade" "$mode"
    done
done
expression() {
    printf '%s%s%s\n' '(module X (export main) (import) (fn main (params) u64
      (bounds (stack 65536) (steps 15000000)) (body (return ' "$1" '))))' >"$d/bad"
}
for expr in '(+ 1)' '(and true)' '(or)' '(- 1 2 3)' '(== 1 2 3)' '(/ 1 2 3)'; do
    expression "$expr"
    reject 3 E003 "$blade" build
done
for expr in '(+ 18446744073709551615 1 0)' '(* 18446744073709551615 2 0)'; do
    expression "$expr"
    reject 6 "Unproved VC" "$blade" build
done
args=' 1'
while [ "${#args}" -lt 506 ]; do args="$args 1"; done
expression "(^$args)"
fresh_build "$d/deep" "$blade" build "$d/bad"
status 1 "$d/deep"
checks=$((checks + 1))
expression "(^$args 1)"
reject 9 E009 "$blade" build
grep -Fq 'depth exceeds 256' "$d/log"
args=' 1'
while [ "${#args}" -lt 65536 ]; do args=$args$args; done
expression "(^$args)"
reject 9 E009 "$blade" build --target=wasm32
grep -Fq 'exceeds node capacity' "$d/log"

# A type export names the private record without granting access to it.
meter() {
    cat <<END
(module M (export Meter make-meter read-meter ${3:-}) (import)
  $1
  (struct $2 (n u64))
  (fn make-meter (params (n u64)) Meter (bounds (stack 128) (steps 100))
    (spec (ensures (meter-value result n))) (body (return ($2 n))))
  (fn read-meter (params (m (ref Meter))) u64 (uses (read m))
    (bounds (stack 128) (steps 100)) (spec (ensures (meter-value m result)))
    (body (return m.n))))
END
}
meter '(type Meter Rep)' Rep >"$d/opaque"
meter '' Meter >"$d/open"
"$blade" audit "$d/opaque" >"$d/view"
grep -Fxq '(type Meter)' "$d/view"
expect_miss 'private representation in public API' grep -Fq Rep "$d/view"
checks=$((checks + 2))

consumer() {
    cat >"$d/bad" <<END
(module App (export main) (import M) $1
  (fn main (params) u64 (uses linux) (bounds (stack 512) (steps 1024))
    (body (var m Meter (make-meter 21)) (let r (ref m)) $2 (return (read-meter r)))))
END
}
consumer '' ''
cp "$d/bad" "$d/client"
consumer '' '(let alias r) (set! (field alias n) 3)'
for mode in build --mode=dev --mode=release --mode=trace; do
    for api in open opaque; do
        fresh_build "$d/$api.exe" "$blade" "$mode" --nonfunc "$d/client" "$d/$api"
    done
    cmp "$d/open.exe" "$d/opaque.exe"
    status 21 "$d/opaque.exe" 2>/dev/null
    checks=$((checks + 2))
    reject 23 'private record representation' "$blade" "$mode" "$d/opaque"
done
for action in check audit; do
    expect_status 23 "$blade" "$action" --std "$d/bad" "$d/opaque" 2>"$d/log"
    grep -Fq 'private record representation' "$d/log"
    controls=$((controls + 1))
done
for attempt in '(var x Meter)' '(var x (ref Meter))' '(var x (array Meter 2))' \
    '(let x (Meter 1))' '(let x m.n)' '(let x (field r n))' '(set! r.n 1)' \
    '(let x (view-as u8 (ref-window r)))' '(var a (array u8 8)) (let x (view-as Meter a))' \
    '(call openat 0 (ref-window r) 0 0)' \
    '(call read 0 (ref-window r))' '(call write 1 (ref-window r))'; do
    consumer '' "$attempt"
    reject 23 'private record representation' "$blade" build "$d/opaque"
done
for aggregate in '(struct Box (m (array Meter 2)))' '(enum Box u8 (Some 1 Meter))' \
    '(struct Wrap (generic T) (m T)) (instance Box Wrap Meter)'; do
    consumer "$aggregate" '(var x Box)'
    reject 23 'implicit initialization' "$blade" build "$d/opaque"
done
meter '(type Meter Rep) (struct Local (m Rep)) (struct Outer (inner Local))' Rep Outer >"$d/bad"
reject 23 'implicit initialization' "$blade" build "$d/client"
printf 'ergonomics_checks=%d ergonomics_controls=%d\n' "$checks" "$controls"
