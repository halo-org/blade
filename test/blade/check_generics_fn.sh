#!/bin/sh
# A concrete control generated from the six fixed, canonical fixture bodies.
# No compiler output is used to infer the arguments or helper call targets.
set -efu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
d=$(mktemp -d)
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
bin=${1:-$d/bin}
if [ "$#" = 0 ]; then ./bootstrap.sh "$bin"; fi
cc=$bin/blade_rel
lib=test/blade/generics_fn.blade
run=test/blade/generics_run.blade
for f in "$lib" "$run"; do
    "$cc" fmt "$f" >"$d/fmt"
    cmp "$f" "$d/fmt"
done

# Put the driver first so the appended private helpers have the same
# declaration order in both compilations. Specialize only fixture tokens.
replace() {
    left= rest=$line
    while :; do
        case $rest in
            *"$1"*) left=$left${rest%%"$1"*}$2; rest=${rest#*"$1"} ;;
            *) line=$left$rest; break ;;
        esac
    done
}
section=header
while IFS= read -r line; do
    case $line in
        '  (fn '*'(generic '*)
            section=${line#*'(fn '}; section=${section%% *}
            replace '(generic T (needs lt (params (x T) (y T)) bool))' ''
            replace '(generic T)' '' ;;
        '  (instance '*) break ;;
    esac
    printf '%s\n' "$line" >>"$d/$section"
done <"$lib"
{
    cat "$d/header"
    for group in 'push pop sort binary_search' sort_prefix swap; do
        for suffix in 32 64 Item; do
            case $suffix in Item) t=Item ;; *) t=u$suffix ;; esac
            for f in $group; do
                while IFS= read -r line; do
                    replace ' T' " $t"
                    replace '(lt ' "(lt$suffix "
                    replace ' lt' " lt$suffix"
                    replace 'call swap ' "call swap$suffix "
                    replace ' sort_prefix' " sort_prefix$suffix"
                    case $f in
                        sort_prefix) ;;
                        binary_search) replace '(fn binary_search ' "(fn search$suffix " ;;
                        *) replace "(fn $f " "(fn $f$suffix " ;;
                    esac
                    printf '%s\n' "$line"
                done <"$d/$f"
            done
        done
    done
    printf ')\n'
} >"$d/baseline"
"$cc" fmt "$d/baseline" >"$d/concrete"
generic=$(wc -l <"$lib")
concrete=$(wc -l <"$d/concrete")
[ "$((generic * 2))" -lt "$concrete" ]
printf 'generic_lines=%d concrete_lines=%d\n' "$generic" "$concrete"
"$cc" build --nonfunc "$run" "$lib" -o "$d/gated"
"$d/gated"
for mode in dev release; do
    case $mode in dev) compiler=$bin/blade1 ;; release) compiler=$cc ;; esac
    "$compiler" "--mode=$mode" --nonfunc "$run" "$lib" -o "$d/program"
    "$compiler" "--mode=$mode" --nonfunc "$run" "$d/concrete" -o "$d/base"
    cmp "$d/base" "$d/program"
    "$bin/blade1" verify "$d/program"
    "$cc" verify "$d/program"
    "$d/program"
done
"$cc" audit --status "$lib" "$run" >"$d/status"
grep -Fq 'template GenericCollections.sort (not verified)' "$d/status"
grep -Fq 'export fn GenericCollections.sortItem' "$d/status"
grep -Fq 'requires [unproved] (strict_weak_order ltItem)' "$d/status"

# The provider's private helper and the client's private operation have the
# same names as unrelated declarations on the other side of the import.
cap='(bounds (stack 1024) (steps 4096))'
leaf='(bounds (stack 128) (steps 128))'
provider() {
    cat >"$d/provider" <<EOF
(module Provider (export choose) (import)
  (axiom Order (total_order))
  (fn accept (params (x bool)) bool $leaf (body (let y x) (return $1)))
  (fn before (params (x u64) (y u64)) bool $leaf (body (return false)))
  (fn choose (generic T (needs lt (params (x T) (y T)) bool))
    (params (a T) (b T)) T $cap (spec (ensures (minimum lt result a b)))
    (body (let first (lt a b)) (when (accept $2) (body (return a))) (return b))))
EOF
}
client() {
    cat >"$d/client" <<EOF
(module Client (export main pick) (import Provider)
  (struct Item (layout 8 8) (value u64 0))
  (fn accept (params (x bool)) bool $leaf (body (return false)))
  (fn before (params (x Item) (y Item)) bool $leaf
    (body (let key x.value) (return (< $1 y.value))))
  (fn alternative (params (x Item) (y Item)) bool $leaf
    (body (return (< x.value y.value))))
  (instance pick choose Item $2)
  (fn main (params) u64 (bounds (stack 2048) (steps 16384))
    (spec (ensures (== result 0)))
    (body (let x (pick (Item 3) (Item 5))) (assert (== x.value 3)) (return 0))))
EOF
}
cache() {
    "$cc" build --nonfunc --cache "$d/client" "$d/provider" -o "$d/app" 2>"$d/log" || {
        cat "$d/log" >&2; exit 1;
    }
    "$d/app"
    grep -Fxq "cache $1: $d/provider" "$d/log"
    grep -Fxq "cache $2: $d/client" "$d/log"
    if [ -f "$d/last" ] && [ "$2" = miss ]; then
        if cmp -s "$d/last" "$d/client.biface" || cmp -s "$d/prior" "$d/client.bproof"; then
            echo 'stale instance identity' >&2; exit 1
        fi
    fi
    cp "$d/client.biface" "$d/last"
    cp "$d/client.bproof" "$d/prior"
}
provider y first
client key before
cache miss miss
cache hit hit
"$cc" --cache --nonfunc build "$d/client" "$d/provider" -o "$d/prefixed" 2>"$d/log"
grep -Fxq "cache hit: $d/client" "$d/log"
cmp "$d/app" "$d/prefixed"
"$cc" audit "$d/client" "$d/provider" >"$d/audit"
grep -Fxq 'trust Client Provider.Order' "$d/audit"
grep -Fq '(instance pick choose Item before)' "$d/audit"
"$cc" audit --status "$d/client" "$d/provider" >"$d/status"
grep -Fq 'ensures [unproved] (minimum before result a b)' "$d/status"
provider x first
cache miss miss
provider x '(not (not first))'
cache miss miss
client x.value before
cache hit miss
client x.value alternative
cache hit miss
cache hit hit

# Types precede operations, even where the signatures use them in reverse.
cat >"$d/multi" <<EOF
(module Ordered (export main) (import)
  (fn chain (generic A B (needs widen (params (x A)) B) (needs fold (params (y B)) A))
      (params (v A)) A $cap (body (return (fold (widen v)))))
  (fn up (params (x u32)) u64 $leaf (body (return (+ (u64 x) 2))))
  (fn down (params (y u64)) u32 $leaf (body (return (u32 (- y 1)))))
  (instance bump chain u32 u64 up down)
  (enum Side u32 (Left 1) (Right 2))
  (fn pick (generic T) (params (x T) (y T) (side Side)) T $cap
    (body (match side (case Left (body (return x))) (case Right (body (return y))))))
  (instance pick32 pick u32)
  (instance pick64 pick u64)
  (fn main (params) u64 (bounds (stack 2048) (steps 16384))
    (body (assert (== (bump 41) 42))
          (assert (== (pick32 11 22 Side.Left) 11))
          (assert (== (pick64 33 44 Side.Right) 44)) (return 0))))
EOF
"$cc" build --nonfunc "$d/multi" -o "$d/multi-app"
"$d/multi-app"

rejected=0
reject() {
    code=$1; shift
    rc=0
    "$@" >"$d/out" 2>"$d/err" || rc=$?
    if [ "$rc" != "$code" ] || [ -e "$d/rejected" ]; then
        printf 'expected %s, got %d: %s\n' "$code" "$rc" "$*" >&2
        cat "$d/bad" "$d/err" >&2
        exit 1
    fi
    rejected=$((rejected+1))
}
cp "$d/client" "$d/bad"
printf X | dd of="$d/client.bproof" conv=notrunc bs=1 count=1 2>/dev/null
reject 8 "$cc" build --cache "$d/client" "$d/provider" -o "$d/rejected"
reject 6 "$cc" audit --strict "$d/client" "$d/provider"
reject 3 "$cc" build "$d/client" "$d/provider" "$d/provider" -o "$d/rejected"

# Unlike the ordinary backend, boot must not erase an unresolved template.
code=0
"$bin/lisp0" boot/boot.lisp "$lib" "$run" -o "$d/rejected" >"$d/log" 2>&1 || code=$?
[ "$code" != 0 ]
[ ! -e "$d/rejected" ]
grep -Fq 'generic declarations require Direct' "$d/log"

identity="(fn id (generic T) (params (x T)) T $leaf (body (return x)))"
less="(fn less (params (x u32) (y u32)) bool $leaf (body (return (< x y))))"
need='(generic T (needs lt (params (x T) (y T)) bool))'
comparison="(fn compare $need (params (x T) (y T)) bool $cap (body (return (lt x y))))"
entry="(fn main (params) u64 $cap (body (return 0)))"
bad() {
    printf '(module Invalid (export main) (import) %s %s)\n' "$2" "${3:-$entry}" >"$d/bad"
    reject "$1" "$cc" build --nonfunc "$d/bad" -o "$d/rejected"
}
bad 3 '(instance f id)'
bad 3 "(fn id (generic) (params) u32 $leaf (body (return 0)))"
bad 4 "$identity (instance i id u32 u64)"
bad 4 "$comparison (instance i compare u32)"
bad 12 "$identity (instance i id Unknown)"
bad 4 "$identity (instance i id i32)"
bad 4 "(struct Bad (layout 8 8) (x (ref Bad) 0)) $identity (instance i id Bad)"
bad 12 "$comparison (instance i compare u32 missing)"
bad 12 '(instance i missing u32)'
bad 4 "$less (instance i less u32)"
bad 4 "$comparison $less (instance i compare u64 less)"
bad 4 "$comparison $identity (instance i compare u32 id)"
bad 3 "$identity (instance i id u32) (instance i id u32)"
bad 30 "$identity" "(fn main (params) u64 $cap (body (return (id 0))))"
bad 4 "(fn f (generic T T) (params (x T)) T $leaf (body (return x)))"
bad 4 "(fn f (generic T (needs T (params) T)) (params) T $leaf (body (return 1)))"
bad 4 "(fn f (generic T (needs op (params (x T) (x T)) T)) (params) T $leaf (body (return 1)))"
bad 12 "(fn f (generic T (needs op (params (x Missing)) T)) (params) T $leaf (body (return 1)))"
bad 4 "(fn f (generic T) (params (T T)) T $leaf (body (return T)))"
bad 4 "(fn f $need (params (x T)) T $leaf (body (let lt 1) (return x)))"
bad 4 '(instance a b u32) (instance b a u32)'
bad 4 "(fn f (generic T) (params (x T)) T $leaf (body (return (g x))))
       (fn g (generic T) (params (x T)) T $leaf (body (return (f x)))) (instance a f u32)"
bad 4 "(fn f (generic T) (params (x T)) T $leaf (body (return (g x))))
       (fn g (generic U) (params (x U)) U $leaf (body (return x))) (instance a f u32)"
actual="$comparison (instance i compare u32 op)"
args='(params (x u32) (y u32))'
bad 4 "$actual (fn op $args u32 $leaf (body (return x)))"
bad 4 "$actual (fn op (params (x u32)) bool $leaf (body (return false)))"
bad 4 "$actual (fn op $args bool (uses (write x)) $leaf (body (return false)))"
bad 4 "$actual (fn op $args bool (uses (read z)) $leaf (body (return false)))"
bad 4 "$actual (fn op $args bool $leaf (body (call write 2 \"!\") (return false)))"
bad 4 "$actual (fn op $args bool $leaf (body (return (impure))))
       (fn impure (params) bool $leaf (body (let buf (mmap 4096)) (return false)))"
bad 4 "$actual (fn op $args bool $leaf (body (return (i x y))))"
bad 6 "(fn f (generic T) (params (x T)) T $leaf (spec (ensures (!= result x)))
       (body (return x))) (instance i f u32)"
bad 53 "(fn f (generic T) (params (x T)) T (bounds (stack 64) (steps 1))
        (body (return x))) (instance i f u32)"
bad 8 "(fn f (generic T) (params (x T)) T (bounds (stack 1) (steps 16))
       (body (return x))) (instance i f u32)"

bad 4 "(fn f $need (params (x T) (y T)) bool $leaf (body (return false)))
       (instance i f u32 i)"
bad 12 "(fn f (generic T) (params (x Unknown)) T $leaf (body (return 0)))"

# Hit the clone budget, not input size or an unrelated backend limit.
{
    printf '(module Exhaust (export main) (import) %s\n' "$entry"
    printf '(fn f (generic T) (params (x T)) T %s (body\n' "$cap"
    n=0
    while [ "$n" -lt 512 ]; do printf '(assert true)\n'; n=$((n+1)); done
    printf '(return x)))\n'
    n=0
    while [ "$n" -lt 256 ]; do printf '(instance k%d f u32)\n' "$n"; n=$((n+1)); done
    printf ')\n'
} >"$d/bad"
reject 4 "$cc" build "$d/bad" -o "$d/rejected"
grep -Fq 'Invalid generic declaration or instance:' "$d/err"

ct='(meta ct true)'
ctfn="(fn decide $need (params (x T) (y T)) bool $ct $cap (body (return (lt x y))))
      (instance test decide u32 less)"
bad 4 "$ctfn $less"
for mode in dev release; do
    # The operation is branch-free. This branch is inside the instance.
    cat >"$d/bad" <<EOF
(module Ct (export main) (import)
  (fn decide $need (params (x T) (y T)) bool $ct $cap
    (body (when (lt x y) (body (return true))) (return false)))
  (instance test decide u32 less)
  (fn less $args bool $ct $leaf (body (return (< x y)))) $entry)
EOF
    "$cc" "--mode=$mode" --nonfunc "$d/bad" -o "$d/ct"
    reject 8 "$cc" verify "$d/ct"
    for branch in no yes; do
        case $branch in
            no) expr='(return (< x y))' ;;
            yes) expr='(when (< x y) (body (return true))) (return false)' ;;
        esac
        printf '(module Ct (export main) (import) %s (fn less %s bool %s %s (body %s)) %s)\n' \
            "$ctfn" "$args" "$ct" "$leaf" "$expr" "$entry" >"$d/bad"
        "$cc" "--mode=$mode" --nonfunc "$d/bad" -o "$d/ct"
        if [ "$branch" = no ]; then "$cc" verify "$d/ct"; else reject 8 "$cc" verify "$d/ct"; fi
    done
done
printf 'generic_image_comparisons=2 generic_controls=%d\n' "$rejected"
