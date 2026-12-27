#!/bin/sh
case $0 in */*) . "${0%/*}/unit_common.sh" ;; *) . ./unit_common.sh ;; esac
set -f
checks=0 controls=0

for style in auto explicit tail; do
    if [ "$style" != explicit ]; then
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
    literal=true
    if [ "$style" != tail ]; then
        result="(return $result)"
        proved="(return $proved)"
        literal='(return true)'
    fi
    cat >"$d/native.$style" <<EOF
(module X (export main) (import)
  (struct Envelope $envelope)
  (enum Option u16 (None 0) (Some 1 T))
  (struct Wire (layout 32 8) (tag u8 0) (code u64 16))
  (struct T $fields)
  (fn skip (params (n u64)) bool (uses linux) (bounds (stack 256) (steps 512))
    (body (call exit-group 99) $literal))
  (fn main (params) u64 (uses linux) (bounds (stack 1024) (steps 65536))
    (body
      (var t T) (var envelope Envelope) (var w Wire)
      (set! w.code 3) (set! t.x 2) (set! t.y w.code) (put t.z 2 4) (set! t.q 5)
      (let a $sum) (let b $product) (let d $value)
      (when $branch (body (return 255)))
      $result)))
EOF
    cat >"$d/flat.$style" <<EOF
(module X (export run) (import)
  (struct T $flat)
  (fn skip (params (n u32)) bool (bounds (stack 128) (steps 512)) (body $literal))
  (fn run (params (t (ref T)) (m u32) (s u32)) u32 (uses (write t))
    (bounds (stack 1024) (steps 65536))
    (body
      (set! t.x (u8 2)) (set! t.y 9) (set! t.z (u8 3))
      (let a $small) (let b $product) (let d $value)
      (when $branch (body (return 255)))
      $result)))
EOF
    cat >"$d/mir.$style" <<EOF
(module X (export main) (import) (struct T $flat)
  (fn main (params) u64 (bounds (stack 1024) (steps 65536))
    (body (let d $logic) (when $guard (body (return 7))) $proved)))
EOF
    "$blade" fmt "$d/native.$style" >"$d/first"
    "$blade" fmt "$d/first" >"$d/second"
    cmp "$d/first" "$d/second"
    "$blade" core "$d/first"
    grep -Fq "$sum" "$d/first"
    grep -Fq '(code u64 16)' "$d/first"
    if [ "$style" != explicit ]; then
        grep -Fxq '  (struct T' "$d/first"
        grep -Fxq '    (z (array u16 4))' "$d/first"
    fi
    if [ "$style" = tail ]; then
        grep -Fxq "      $result)))" "$d/first"
    fi
    checks=$((checks + 1))
done

cat >"$d/public" <<'EOF'
(module X (export T f) (import)
  (struct T (open-record) (inv (< (+ self.x 1 2) 10)) (x u8) (y u64))
  (fn f (params (x u64)) u64 (bounds (stack 256) (steps 65536))
    (spec (ensures (== result (^ x 1 2 3))))
    (body (return (^ x 1 2 3)))))
EOF
"$blade" audit "$d/public" >"$d/view"
grep -Fxq '(struct T (open-record) (inv (< (+ self.x 1 2) 10)) (x u8) (y u64))' "$d/view"
grep -Fq '(ensures (== result (^ x 1 2 3)))' "$d/view"
checks=$((checks + 2))

compare() {
    source=$1; shift
    for style in auto explicit tail; do
        fresh_build "$d/$style" "$@" "$d/$source.$style"
    done
    cmp "$d/auto" "$d/explicit"
    cmp "$d/auto" "$d/tail"
    checks=$((checks + 2))
}
for mode in build --mode=dev --mode=release --mode=trace boot; do
    if [ "$mode" = boot ]; then
        compare native "$bin/lisp0" boot/boot.lisp
        chmod +x "$d/auto"
    else
        compare native "$blade" "$mode"
        if [ "$mode" = build ]; then verify_both 0 "$d/auto"; fi
    fi
    status 39 "$d/auto"
    checks=$((checks + 1))
done
for target in wasm32 arm64; do
    compare flat "$blade" build "--target=$target"
done
for mode in dev release; do
    for style in auto explicit tail; do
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
    cmp "$d/auto" "$d/tail"
    cmp "$d/auto.btv" "$d/tail.btv"
    checks=$((checks + 4))
done

# The first call uses a later declaration and an imported signed constant.
# The second passes a local with the same name as the declaration.
printf '%s\n' '(module Values (export Right) (import) (const Right i8 3))' >"$d/values"
for style in named literal; do
    if [ "$style" = named ]; then left=Left right=Right; else left=27 right=3; fi
    cat >"$d/$style.src" <<EOF
(module Arguments (export main) (import Values)
  (fn sum (params (a u8) (b i16)) u64 (bounds (stack 128) (steps 64))
    (body (return (+ (u64 a) (u64 b)))))
  (fn main (params) u64 (bounds (stack 512) (steps 512))
    (body (let first (sum $left $right)) (let Left 9) (return (+ first (sum Left $right)))))
  (const Left u8 27))
EOF
done
for mode in build --mode=dev --mode=release --mode=trace; do
    for style in named literal; do
        fresh_build "$d/$style" "$blade" "$mode" "$d/$style.src" "$d/values"
    done
    cmp "$d/named" "$d/literal"
    status 42 "$d/named"
    checks=$((checks + 2))
done

# Only a zero hint rules out a local. After shadowing, the last slot for
# keep can be out of scope or reused. Both lookups need the outer keep.
cat >"$d/scopes" <<'EOF'
(module Scopes (export main) (import)
  (const Limit u64 42)
  (fn main (params) u64 (bounds (stack 256) (steps 512))
    (body
      (let keep Limit)
      (when true (body (let keep 17) (let Limit keep) (assert (== Limit 17))))
      (assert (== keep 42))
      (let a 3) (let b a)
      (assert (== keep Limit))
      (assert (== b 3))
      keep)))
EOF
for mode in build --mode=dev --mode=release --mode=trace; do
    fresh_build "$d/slots" "$blade" "$mode" "$d/scopes"
    status 42 "$d/slots"
    checks=$((checks + 1))
done

# The last inferred field offset belongs to the struct and its module.
cat >"$d/consumer" <<'EOF'
(module App (export main) (import Records Values)
  (fn main (params) u64 (bounds (stack 1024) (steps 4096))
    (body
      (var x Packet) (var buf (array Packet 2))
      (set! x.tag 2) (set! x.base 30) (put x.tail 2 7)
      (put buf 1 x) (let y (at buf 1))
      (return (+ (u64 y.tag) y.base (at y.tail 2) (u64 Right))))))
EOF
header='(module Records (export Packet) (import) (struct Packet (open-record)'
for inv in '' '(inv (< self.tag 10))'; do
    printf '%s\n' "$header $inv (tag u8) (base u64) (tail (array u16 3))))" >"$d/last"
    printf '%s\n' "$header (layout 24 8) $inv (tag u8 0) (base u64 8) (tail (array u16 3) 16)))" >"$d/layout"
    for mode in build --mode=dev --mode=release boot; do
        if [ "$mode" = boot ]; then
            set -- "$bin/lisp0" boot/boot.lisp
        else
            set -- "$blade" "$mode"
        fi
        fresh_build "$d/auto" "$@" "$d/last" "$d/values" "$d/consumer"
        fresh_build "$d/reverse" "$@" "$d/consumer" "$d/values" "$d/last"
        fresh_build "$d/explicit" "$@" "$d/layout" "$d/values" "$d/consumer"
        cmp "$d/auto" "$d/explicit"; cmp "$d/auto" "$d/reverse"
        if [ "$mode" = boot ]; then chmod +x "$d/auto"; fi
        status 42 "$d/auto"
        checks=$((checks + 3))
    done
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
cat >"$d/bad" <<'EOF'
(module Records (export Packet) (import)
  (struct Packet (tag u8) (base u64)
    (tag (array u16 3))))
EOF
reject 42 'duplicate field' "$blade" build "$d/consumer" "$d/values"
grep -Fq "$d/bad:3:6" "$d/log"
grep -Fq "$d/bad:2:11" "$d/log"
printf '%s\n' '(module Values (export) (import) (const Right i8 3))' >"$d/bad"
reject 12 "unresolved name 'Right'" "$blade" build "$d/named.src"
cat >"$d/bad" <<'EOF'
(module Incompatible (export main) (import)
  (const Numeric u8 1)
  (fn accepts (params (b bool)) u64 (bounds (stack 128) (steps 64)) (body (return 0)))
  (fn main (params) u64 (bounds (stack 512) (steps 512)) (body (return (accepts Numeric)))))
EOF
reject 21 "expected 'bool', found 'u8'" "$blade" build

proof() {
    cat >"$d/bad" <<EOF
(module X (export main) (import)
  (fn id (params (x u64)) u64 (bounds (stack 128) (steps 64))
    (spec (ensures (== result x))) (body $1))
  (fn main (params) u64 (bounds (stack 256) (steps 512))
    ${3-} (body (let y 42) $2)))
EOF
}
post='(spec (ensures (== result 42)))'
proof '(return x)' '(return (id y))' "$post"
"$blade" audit --status "$d/bad" >"$d/explicit.status"
proof x '(id y)' "$post"
"$blade" audit --status "$d/bad" >"$d/tail.status"
cmp "$d/explicit.status" "$d/tail.status"
grep -Fq 'ensures [proved] (== result 42)' "$d/tail.status"
fresh_build "$d/cold" "$blade" build --cache "$d/bad" 2>"$d/log"
grep -Fq 'cache miss:' "$d/log"
fresh_build "$d/hot" "$blade" build --cache "$d/bad" 2>"$d/log"
grep -Fq 'cache hit:' "$d/log"
cmp "$d/cold" "$d/hot"
status 42 "$d/hot"
checks=$((checks + 6))
proof x '(id 41)' "$post"
reject 6 'Unproved VC: ensures main' "$blade" build --cache
proof x 'true'
reject 21 "expected 'u64', found 'bool'" "$blade" build
grep -Fq '^^^^ incompatible type here' "$d/log"
proof x '(set y 42)'
reject 12 "unresolved name 'set'" "$blade" build
proof x 'y (return 0)'
reject 3 "expected ')'" "$blade" build
proof x '(when true (body y)) y'
reject 3 'expected a statement' "$blade" build
proof x '(proof)'
reject 3 'a final expression' "$blade" build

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
proof x "(^$args 1)"
reject 9 'depth exceeds 256' "$blade" build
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
  (struct $2 ${4:-} (n u64))
  (fn make-meter (params (n u64)) Meter (bounds (stack 128) (steps 100))
    (spec (ensures (meter-value result n))) (body (return ($2 ${5:-} n))))
  (fn read-meter (params (m (ref Meter))) u64 (uses (read m))
    (bounds (stack 128) (steps 100)) (spec (ensures (meter-value m result)))
    (body (return m.n))))
END
}
meter '(type Meter Rep)' Rep >"$d/opaque"
meter '' Meter '' '(open-record)' >"$d/open"
meter '' Meter >"$d/closed"
"$blade" audit "$d/closed" >"$d/view"
grep -Fxq '(type Meter)' "$d/view"
expect_miss 'private field declaration in public API' grep -Fq '(struct Meter' <"$d/view"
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
wrap='(struct Pair (a Meter) (b Meter)) (struct Nest (p Pair))
  (fn copy (generic T) (params (x T)) T (bounds (stack 128) (steps 128))
    (body (var y T x) (return y))) (instance copy-meter copy Meter)
  (struct Wrap (generic T) (m T)) (instance Box Wrap Meter)
  (enum Answer u8 (Some 1 Meter) (Absent 0))'
consumer "$wrap" '(let p (Pair (copy-meter m) m)) (let z (Nest p)) (let box (Box z.p.a))
  (let ans (Some box.m)) (set! m (payload ans Some))'
cp "$d/bad" "$d/client"
consumer '' '(let alias r) (set! (field alias n) 3)'
for mode in build --mode=dev --mode=release --mode=trace; do
    for api in open closed opaque; do
        fresh_build "$d/$api.exe" "$blade" "$mode" --nonfunc "$d/client" "$d/$api"
    done
    cmp "$d/open.exe" "$d/opaque.exe"
    cmp "$d/open.exe" "$d/closed.exe"
    status 21 "$d/opaque.exe" 2>/dev/null
    checks=$((checks + 3))
    reject 23 'private record representation' "$blade" "$mode" "$d/closed"
    reject 23 'private record representation' "$blade" "$mode" "$d/opaque"
    expect_miss 'private field declaration' grep -Fq 'struct Rep' "$d/log"
done
# Recheck both access and layout when the same source paths are cached.
cp "$d/open" "$d/api"
fresh_build "$d/field" "$blade" build --cache "$d/api" "$d/bad" 2>"$d/log"
cp "$d/closed" "$d/api"
reject 23 'private record representation' "$blade" build --cache "$d/api"
cp "$d/opaque" "$d/api"
reject 23 'private record representation' "$blade" build --cache "$d/api"
fresh_build "$d/narrow" "$blade" build --cache "$d/api" "$d/client" 2>"$d/log"
meter '(type Meter Rep)' Rep '' '(pad u64)' 18 >"$d/api"
fresh_build "$d/wide" "$blade" build --cache "$d/api" "$d/client" 2>"$d/log"
fresh_build "$d/fresh" "$blade" build "$d/api" "$d/client"
cmp "$d/fresh" "$d/wide"
expect_miss 'layout shift unchanged' cmp -s "$d/narrow" "$d/wide"
status 21 "$d/wide"
checks=$((checks + 3))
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
    reject 23 'private record representation' "$blade" build "$d/closed"
done
for attempt in '(var x Pair)' '(var x (array Nest 2))' '(var x Answer)' '(var x Box)' \
    '(var x (array u8 16)) (let y (view-as Nest x))' \
    '(var x Box (Box m)) (let y (view-as u8 (ref-window (ref x))))' \
    '(var x Pair (Pair m m)) (call read 0 (ref-window (ref x)))'; do
    consumer "$wrap" "$attempt"
    reject 23 'private record storage' "$blade" build "$d/opaque"
    reject 23 'private record storage' "$blade" build "$d/closed"
done
# Instantiating a template in a client does not transfer authority over
# that template, even if the client reexports the specialized name.
for visibility in '' '(open-record)'; do
    cat >"$d/box" <<END
(module Boxes (export Box) (import) (struct Box $visibility (generic T) (secret T)))
END
    cat >"$d/bad" <<'END'
(module User (export main Concrete) (import Boxes) (instance Concrete Box u64)
  (fn main (params) u64 (bounds (stack 128) (steps 128))
    (body (var b Concrete (Concrete 17)) (return b.secret))))
END
    if [ -z "$visibility" ]; then
        reject 23 'private record representation' "$blade" build "$d/box"
        "$blade" audit "$d/box" >"$d/view"
        expect_miss 'private template layout' grep -Fq secret "$d/view"
    else
        fresh_build "$d/record" "$blade" build "$d/box" "$d/bad"
        status 17 "$d/record"
    fi
    checks=$((checks+1))
done
consumer '(type Alias Meter)' '(var forged Alias)'
reject 15 "does not refer to a type" "$blade" build "$d/closed"
consumer '' '(let typo (field m nn))'
reject 23 'private record representation' "$blade" build "$d/closed"
expect_miss 'private field suggestion' grep -Eq 'available fields|did you mean|struct Meter' "$d/log"
consumer '' '(let typo m.unknown-field)'
reject 23 'private record representation' "$blade" build "$d/closed"
for claim in '(== result x.n)' '(== result (field (old x) n))' '(== x (Meter 0))' \
    '(== result (field (make-meter 12) n))'; do
    consumer "(fn probe (params (x Meter)) u64 (uses (read x))
        (bounds (stack 128) (steps 128)) (spec (ensures (observed $claim))) (body (return 0)))" ''
    reject 23 'private record representation' "$blade" build "$d/closed"
    fresh_build "$d/spec" "$blade" build "$d/open" "$d/bad"
    checks=$((checks + 1))
done
consumer "$wrap" '(let p (Pair m))'
reject 29 'wrong number of fields' "$blade" build "$d/opaque"
consumer '(struct Mixed (layout 8 8) (m Meter 0) (n u64 0))' ''
reject 42 'overlaps previous field' "$blade" build "$d/opaque"
meter '(type Meter Rep) (struct Local (m Rep)) (struct Outer (open-record) (inner Local))' Rep Outer >"$d/nested"
consumer '' '(var box Outer)'
reject 23 'private record storage' "$blade" build "$d/nested"
# An unused private alias does not seal a pre-existing public aggregate.
meter '(type Unused Private) (struct Private (open-record) (n u64)) (struct Outer (open-record) (p Private))' Meter Outer >"$d/helper"
fresh_build "$d/legacy" "$blade" build "$d/helper" "$d/bad"
status 21 "$d/legacy"
checks=$((checks + 1))

# The public name is unique and owns the hidden invariant's obligations.
meter '(type Meter Rep) (type Span Rep)' Rep Span >"$d/bad"
reject 23 'ambiguous private record export' "$blade" build "$d/client"
meter '(type Meter Rep) (struct Public (m Rep))' Rep Public >"$d/bad"
reject 23 'private representation in exported signature' "$blade" build "$d/client"
meter '(type Meter Rep)
  (fn leak (params (p (ref Rep))) u64 (bounds (stack 64) (steps 64))
    (spec (ensures (== result 7))) (body (return 7)))' Rep leak >"$d/bad"
expect_status 23 "$blade" audit "$d/bad" >"$d/view" 2>"$d/log"
grep -Fq 'private representation in exported signature' "$d/log"
[ ! -s "$d/view" ]
controls=$((controls + 1))
# Value and generic type binders hide the private name only in their scope.
cat >"$d/units" <<'END'
(module Units (export Meter Counter value copy use) (import)
  (type Counter result) (struct result (count u64))
  (type Meter Rep)
  (fn value (params (Rep u64)) u64 (bounds (stack 64) (steps 64))
    (spec (ensures (== result Rep))) (body Rep))
  (fn copy (generic Rep) (params (x Rep)) Rep (bounds (stack 64) (steps 64))
    (spec (ensures (== result x))) (body x))
  (fn use (generic T (needs Rep (params (n T)) T)) (params (x T)) T
    (bounds (stack 128) (steps 256)) (spec (ensures (== result (Rep x)))) (body (Rep x)))
  (struct Rep (n u64)))
END
"$blade" audit --strict "$d/units" >"$d/view"
grep -Fq 'ensures [proved] (== result Rep)' "$d/view"
cat >"$d/bad" <<'END'
(module App (export main) (import Units) (instance clone copy u64)
  (instance run use u64 value)
  (fn main (params) u64 (bounds (stack 256) (steps 1024)) (body (clone (run 42)))))
END
fresh_build "$d/shadow" "$blade" build --nonfunc "$d/units" "$d/bad"
status 42 "$d/shadow"
checks=$((checks + 2))
# A label in a projection is not a reference to the hidden type.
cat >"$d/fields" <<'END'
(module Fields (export Meter Box Nest read-box) (import)
  (type Meter Rep) (struct Rep (n u64))
  (struct Box (Rep u64)) (struct Nest (box Box))
  (fn read-box (params (x Nest)) u64 (uses (read x)) (bounds (stack 64) (steps 128))
    (spec (ensures (value-of result (field (field x box) Rep)))) (body x.box.Rep)))
END
"$blade" audit "$d/fields" >"$d/view"
grep -Fq '(value-of result x.box.Rep)' "$d/view"
checks=$((checks + 1))
cat >"$d/units" <<'END'
(module Units (export Meter) (import)
  (type Meter Rep) (struct Rep (inv (> self.n 0)) (n u64)))
END
cat >"$d/bad" <<'END'
(module App (export main) (import Units)
  (fn main (params) u64 (bounds (stack 256) (steps 1024)) (body (var m Meter) 0)))
END
for tier in --invariants --nonfunc; do
    reject 23 'private record representation' "$blade" build "$tier" "$d/units"
    expect_miss 'private invariant' grep -Fq self.n "$d/log"
done
meter '(type Meter Rep) (const leak Meter (Rep 1))' Rep leak >"$d/bad"
reject 23 'private representation in exported signature' "$blade" build "$d/client"
for signature in '(params (Rep u64)) Rep' '(generic T (needs f (params (x Rep)) T)) (params (x T)) T'; do
    meter "(type Meter Rep) (fn leak $signature (bounds (stack 64) (steps 64)) (body 0))" Rep leak >"$d/bad"
    reject 23 'private representation in exported signature' "$blade" build "$d/client"
done
meter '(type Meter Rep)' Rep '' '(inv (<= self.n 42))' >"$d/state"
"$blade" audit "$d/state" >"$d/view"
expect_miss 'private invariant' grep -Fq self.n "$d/view"
expect_status 6 "$blade" audit --strict "$d/state" >"$d/view" 2>"$d/log"
grep -Fxq 'export struct M.Meter' "$d/view"
grep -Fq 'unproved_export_clauses=3 ' "$d/view"
checks=$((checks + 3))
cat >"$d/time" <<'END'
(module Time (export Minute one) (import)
  (struct Rep (n u64)) (type Minute Rep)
  (fn one (params) Minute (bounds (stack 128) (steps 64)) (body (return (Rep 1)))))
END
cat >"$d/bad" <<'END'
(module App (export main) (import M Time)
  (fn main (params) u64 (bounds (stack 512) (steps 512))
    (body (var m Meter (one)) (return 1))))
END
reject 21 "expected 'Meter', found 'Minute'" "$blade" build "$d/opaque" "$d/time"

printf 'ergonomics_checks=%d ergonomics_controls=%d\n' "$checks" "$controls"
