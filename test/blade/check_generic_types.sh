#!/bin/sh
# Compare named data instances to independent, explicit concrete layouts.
set -f
case $0 in */*) . "${0%/*}/unit_common.sh" ;; *) . ./unit_common.sh ;; esac
cc=$bin/blade_rel
lib=test/blade/generic_types.blade
run=test/blade/generic_types_run.blade
./check.sh --built "$bin" "$run" "$lib" >"$d/audit"
grep -Fxq 'trust Concrete' "$d/audit"
"$cc" audit --status "$run" "$lib" >"$d/status"
grep -Fxq 'template Families.Option (not verified)' "$d/status"
grep -Fxq 'instance Concrete.Headers size=12 align=4 (enum Headers u8 (Headers.None 0) (Headers.Some 1 Header))' "$d/status"
grep -Fxq 'instance Concrete.FramePoll size=24 align=8 (enum FramePoll u32 (FramePoll.Pending 0) (FramePoll.Ready 1 Frame))' "$d/status"
grep -Fxq 'instance Concrete.Nested (struct Nested (open-record) (layout 24 8) (left u16 0) (right Frame 8))' "$d/status"
grep -Fq 'instance Concrete.Bytes (struct Bytes (open-record) (layout 24 8)' "$d/status"
grep -Fq 'instance Concrete.Words (struct Words (open-record) (layout 48 8)' "$d/status"
grep -Fxq 'export struct Concrete.Words' "$d/status"
grep -Fq 'inv [unproved] (<= self.size 4)' "$d/status"
grep -Fq 'ensures [proved] (== result 0)' "$d/status"

cat >"$d/hand" <<'END'
(module Concrete (export main MaybeWord Headers Outcome FramePoll Words) (import)
  (struct Header (layout 8 4) (request u32 0) (len16 u16 4))
  (enum MaybeWord u8 (MaybeWord.None 0) (MaybeWord.Some 1 u64))
  (enum Headers u8 (Headers.None 0) (Headers.Some 1 Header))
  (enum Outcome u16 (Outcome.Ok 7 u64) (Outcome.Err 257 u32))
  (enum FramePoll u32 (FramePoll.Pending 0) (FramePoll.Ready 1 Frame))
  (struct Nested (layout 24 8) (left u16 0) (right Frame 8))
  (struct Frame (layout 16 8) (left Header 0) (right u64 8))
  (struct Bytes (layout 24 8) (inv (< self.head 4) (<= self.size 4))
    (head u64 0) (size u64 8) (items (array u8 4) 16))
  (struct Words (layout 48 8) (inv (< self.head 4) (<= self.size 4))
    (head u64 0) (size u64 8) (items (array u64 4) 16))
END
for name in Byte Word; do
    case $name in Byte) t=u8 ;; Word) t=u64 ;; esac
    cat >>"$d/hand" <<END
  (fn add$name (params (r (ref ${name}s)) (x $t)) bool
    (uses (write r)) (bounds (stack 256) (steps 128))
    (spec (ensures (== result (< (old r.size) 4))))
    (body (when (== r.size 4) (body (return false)))
      (put r.items (& (+ r.head r.size) 3) x)
      (let n (+ r.size 1)) (assert (<= n 4)) (set! r.size n) (return true)))
  (fn get$name (params (r (ref ${name}s))) $t
    (uses (write r)) (bounds (stack 256) (steps 128))
    (spec (requires (> r.size 0)) (ensures (fifo-pop (old r) r result)))
    (body (assert (> r.size 0)) (let value (at r.items r.head))
      (let pos (& (+ r.head 1) 3)) (assert (< pos 4)) (set! r.head pos)
      (let n (- r.size 1)) (assert (<= n 4)) (set! r.size n) (return value)))
END
done
copy=no
while IFS= read -r line; do
    case $line in '  (fn inspect '*) copy=yes ;; esac
    if [ "$copy" = yes ]; then printf '%s\n' "$line"; fi
done <"$run" >>"$d/hand"

images=0 checks=0
for tier in --mode=dev build --mode=release; do
    compiler=$cc
    if [ "$tier" = --mode=dev ]; then compiler=$bin/blade1; fi
    fresh_build "$d/new" "$compiler" "$tier" --nonfunc "$run" "$lib"
    fresh_build "$d/old" "$compiler" "$tier" --nonfunc "$d/hand"
    cmp "$d/new" "$d/old"
    verify_both 0 "$d/new"
    "$d/new"
    images=$((images+1))
done

# Retag an exported variant without changing any request in the client.
cp "$run" "$d/use"
cp "$lib" "$d/types"
for state in miss hit; do
    fresh_build "$d/initial" "$cc" build --nonfunc --cache "$d/use" "$d/types" 2>"$d/log"
    grep -Fxq "cache $state: $d/use" "$d/log"
done
while IFS= read -r line; do
    case $line in *'(Some 1 T)'*) line='    (Some 2 T))' ;; esac
    printf '%s\n' "$line"
done <"$lib" >"$d/types"
fresh_build "$d/retagged" "$cc" build --nonfunc --cache "$d/use" "$d/types" 2>"$d/log"
grep -Fxq "cache miss: $d/use" "$d/log"
expect_miss 'retagging did not change the image' cmp -s "$d/initial" "$d/retagged"
"$d/retagged"
checks=$((checks+1))

# Change only the provider's private type, then the template, then the
# client's private actual. Each change must invalidate consuming code.
provider() {
    cat >"$d/provider" <<END
(module Provider (export Box prefix-id empty-prefix) (import)
  (struct Private (layout $1 $1) (id u$2 0))
  (fn empty-prefix (params) Private (bounds (stack 64) (steps 16))
    (spec (ensures (empty-prefix-result result))) (body (return (Private 0))))
  (fn prefix-id (params (p Private)) u64 (uses (read p)) (bounds (stack 64) (steps 16))
    (spec (ensures (== result (u64 p.id)))) (body (return (u64 p.id))))
  (struct Box (open-record) (generic T) (prefix Private) (value T) (tail $3)))
END
}
client() {
    cat >"$d/client" <<END
(module Consumer (export main Value) (import Provider)
  (struct Private (layout $1 $1) (id u$2 0))
  (instance Value Box Private)
  (fn main (params) u64 (bounds (stack 512) (steps 128)) (spec (ensures (== result 0)))
    (body (let v (Value (empty-prefix) (Private 0) 0)) (let prefix v.prefix) (let inner v.value)
      (assert (== ${3:-(prefix-id prefix)} 0)) (assert (== inner.id 0)) (return 0))))
END
}
cache() {
    fresh_build "$d/app" "$cc" build --cache --nonfunc "$d/client" "$d/provider" 2>"$d/log" || {
        cat "$d/log" >&2; exit 1;
    }
    grep -Fxq "cache $1: $d/provider" "$d/log"
    grep -Fxq "cache $2: $d/client" "$d/log"
    if [ -e "$d/previous" ] && [ "$2" = miss ]; then
        expect_miss 'stale datatype instance' cmp -s "$d/previous" "$d/client.biface"
        expect_miss 'stale datatype instance' cmp -s "$d/proof" "$d/client.bproof"
        checks=$((checks+1))
    fi
    cp "$d/client.biface" "$d/previous"
    cp "$d/client.bproof" "$d/proof"
    "$cc" audit --status "$d/client" "$d/provider" >"$d/view"
    grep -Fq "instance Consumer.Value (struct Value (open-record) (layout $3 8) (prefix Private 0) (value Private $4)" "$d/view"
    "$d/app"
}
provider 8 64 u8
client 1 8
cache miss miss 16 8
cache hit hit 16 8
provider 4 32 u8
client 8 64
cache miss miss 24 8
provider 8 64 u8
cache miss miss 24 8
provider 8 64 u64
cache miss miss 24 8
client 2 16
cache hit miss 24 8
cache hit hit 24 8

reject() { reject_generic "$@"; checks=$((checks+1)); }
cp "$d/client" "$d/bad"
patch_bytes "$d/client.bproof" 0 X
reject 8 "$cc" build --cache --nonfunc "$d/client" "$d/provider" -o "$d/rejected"
client 8 64 prefix.id
reject 23 "$cc" build --nonfunc "$d/client" "$d/provider" -o "$d/rejected"
grep -Fq "private record representation" "$d/err"
client 8 64 '(prefix-id inner)'
reject 21 "$cc" build --nonfunc "$d/client" "$d/provider" -o "$d/rejected"

# A template keeps its defining module's field permissions.
for op in '(var v T)' '(let v (T 2))' '(let v x.n)' \
    '(var a (array u8 8)) (let v (view-as T a))' '(let v (T 0))'; do
    inv=
    if [ "$op" = '(let v (T 0))' ]; then inv='(inv (> self.n 0))'; fi
    cat >"$d/instance" <<END
(module M (export Meter main) (import G) (type Meter Rep) (struct Rep $inv (n u64))
  (instance run generic-op Rep)
  (fn main (params) u64 (bounds (stack 1024) (steps 4096))
    (body (let v (run (Rep 3))) (return v.n))))
END
    cat >"$d/bad" <<END
(module G (export generic-op) (import)
  (fn generic-op (generic T) (params (x T)) T (bounds (stack 512) (steps 1024))
    (body $op (return x))))
END
    reject 23 "$cc" build --nonfunc "$d/instance" "$d/bad" -o "$d/rejected"
    grep -Fq 'private record representation' "$d/err"
done
reject 6 "$cc" audit --strict "$run" "$lib"
cap='(bounds (stack 1024) (steps 1024))'
entry="(fn main (params) u64 $cap (body (return 0)))"
box='(struct Box (generic T) (value T))'
opt='(enum Option (generic T) u8 (Some 1 T) (None 0))'
small='(struct Small (generic T) (inv (<= self.n 4)) (n T)) (instance S Small u64)'
maybe="$opt (instance M Option u8)"
bad() {
    printf '(module Bad (export main) (import) %s %s)\n' "$2" "${3:-$entry}" >"$d/bad"
    reject "$1" "$cc" build --nonfunc "$d/bad" -o "$d/rejected"
}
bad 3 '(struct X (generic) (v u8))'
bad 3 '(struct X (generic T) (v T 0))'
bad 3 '(struct X (generic T) (layout 8 8) (v T))'
bad 3 '(struct X (generic T (needs f (params) T)) (v T))'
bad 3 '(enum X (generic T) (Some 1 T))'
bad 3 '(enum X (generic) u8 (Some 1 u8))'
bad 3 "$box (instance S Box)"
bad 3 "$box (instance S Box u8) (instance S Box u64)"
bad 4 '(struct Box (generic T T) (x T))'
bad 4 '(enum Bad (generic Bad) u8 (X 0 Bad))'
bad 4 '(enum Bad (generic u8) u8 (X 0 u8))'
bad 4 "$box (instance S Box u8 u8)"
bad 4 "$opt (instance X Option u64 u32)"
bad 4 '(enum R (generic T E) u8 (Ok 0 T) (Err 1 E)) (instance X R u8)'
bad 4 "$box (instance u32 Box u8)"
bad 4 "$box (instance S Box unit)"
bad 12 "$box (instance S Box Unknown)"
bad 12 "$opt (instance M Option Unknown)"
bad 12 '(struct X (generic T) (v u8)) (instance A X Missing)'
bad 12 '(struct X (generic T) (v Missing)) (instance A X u8)'
bad 12 '(enum X (generic T) u8 (Some 1 Missing))'
bad 4 '(struct X (generic T) (v T) (v u8)) (instance A X u64)'
bad 4 '(struct X (generic T) (inv (<= self.bad 1)) (v T)) (instance A X u64)'
bad 4 '(struct X (generic T) (v (array T 65536))) (instance A X u64)'
bad 17 '(struct X (generic T) (v (array T 0))) (instance A X u8)'
bad 50 "$box (instance S Box S)"
bad 50 "$box (instance A Box B) (instance B Box A)"
bad 50 '(struct X (generic T) (v (array T 3))) (instance A X A)'
bad 4 '(enum X (generic T) u8 (Idle 0)) (instance A X u32)'
bad 42 '(enum X (generic T) u8 (Idle 0) (Other 0 T)) (instance A X u32)'
bad 42 '(enum X (generic T) u8 (Other 1 T) (Other 2 T)) (instance A X u32)'
bad 42 '(enum X (generic T) u8 (Other 256 T)) (instance A X u32)'
bad 42 '(enum X (generic T) u64 (Other 1 T)) (instance A X u8)'
bad 42 '(enum X (generic T) u8 (Other 1 (ref T))) (instance A X u8)'
bad 36 "$maybe" "(fn main (params) u64 $cap (body
    (match (M.Some 1) (case M.Some x (body (return (u64 x))))) (return 0)))"
bad 36 "$maybe" "(fn main (params) u64 $cap (body
    (match (M.Some 1) (case M.Some (body)) (case M.None (body))) (return 0)))"
bad 23 "$maybe (instance Other Option u64)" "(fn main (params) u64 $cap (body
    (match (M.Some 1) (case Other.Some x (body)) (case M.None (body))) (return 0)))"
bad 6 "$maybe" "(fn main (params) u64 $cap (spec (ensures (== result 256))) (body
    (match (M.Some 255) (case M.Some x (body (return (+ x 1))))
      (case M.None (body (return 256)))) (return 256)))"

# The same writes and aggregate payloads must fail in both strict profiles.
for profile in --invariants --nonfunc; do
    for source in \
        "$small (fn main (params) u64 $cap (body (let x (S 5)) (return 0)))" \
        "$small (fn main (params) u64 $cap (body (var x S) (set! x.n 5) (return 0)))" \
        "$small $opt (instance V Option S) $entry" \
        "$small (enum E (generic T) u8 (X 0 (array T 2))) (instance V E S) $entry" \
        "$small (enum E (generic T) u8 (X 0 (slice T))) (instance V E S) $entry"; do
        printf '(module Bad (export main) (import) %s)\n' "$source" >"$d/bad"
        reject 6 "$cc" build "$profile" "$d/bad" -o "$d/rejected"
        grep -Fq 'struct invariant' "$d/err"
    done
done

# Store and load a secret through a concrete field. A data-dependent branch
# to the same instantiated method must invalidate the native image.
for tier in --mode=dev --mode=release; do
    for body in '(return b.value)' '(when (== b.value 0) (body (return 1))) (return 0)'; do
        cat >"$d/bad" <<END
(module Ct (export main) (import) $box (instance Word Box u64)
  (fn read-box (generic R) (params (x u64)) u64 (meta ct true)
    $cap (body (var b R) (set! b.value x) $body))
  (instance read-word read-box Word) $entry)
END
        fresh_build "$d/ct" "$cc" "$tier" --nonfunc "$d/bad"
        case $body in
            '(return '*) "$cc" verify "$d/ct" ;;
            *) reject 8 "$cc" verify "$d/ct" ;;
        esac
    done
done

# The bootstrap subset must reject even unused type templates.
for source in "$opt" "$box"; do
    printf '(module Bad (export main) (import) %s %s)\n' "$source" "$entry" >"$d/bad"
    status=0
    "$bin/lisp0" boot/boot.lisp "$d/bad" -o "$d/rejected" >"$d/log" 2>&1 || status=$?
    [ "$status" != 0 ] && no_output "$d/rejected" || exit 1
    grep -Fq 'generic declarations require Direct' "$d/log"
    checks=$((checks+1))
done
printf 'datatype_comparisons=%d datatype_controls=%d\n' "$images" "$checks"
