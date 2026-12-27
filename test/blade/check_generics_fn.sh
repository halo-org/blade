#!/bin/sh
# A concrete control generated from the six fixed, canonical fixture bodies.
# No compiler output is used to infer the arguments or helper call targets.
set -f
case $0 in */*) . "${0%/*}/check_common.sh" ;; *) . ./check_common.sh ;; esac
private_build "$@"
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
fresh_build "$d/gated" "$cc" build --nonfunc "$run" "$lib"
"$d/gated"
comparisons=0
compare_image() {
    cmp "$d/base" "$1"
    verify_both 0 "$1"
    "$1"
    comparisons=$((comparisons+1))
}
for mode in dev release; do
    case $mode in dev) compiler=$bin/blade1 ;; release) compiler=$cc ;; esac
    fresh_build "$d/program" "$compiler" "--mode=$mode" --nonfunc "$run" "$lib"
    fresh_build "$d/base" "$compiler" "--mode=$mode" --nonfunc "$run" "$d/concrete"
    compare_image "$d/program"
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
    fresh_build "$d/app" "$cc" build --nonfunc --cache "$d/client" "$d/provider" 2>"$d/log" || {
        cat "$d/log" >&2; exit 1;
    }
    "$d/app"
    grep -Fxq "cache $1: $d/provider" "$d/log"
    grep -Fxq "cache $2: $d/client" "$d/log"
    if [ -f "$d/last" ] && [ "$2" = miss ]; then
        expect_miss 'stale instance identity' cmp -s "$d/last" "$d/client.biface"
        expect_miss 'stale instance identity' cmp -s "$d/prior" "$d/client.bproof"
    fi
    cp "$d/client.biface" "$d/last"
    cp "$d/client.bproof" "$d/prior"
}
provider y first
client key before
cache miss miss
cache hit hit
fresh_build "$d/prefixed" "$cc" --cache --nonfunc build "$d/client" "$d/provider" 2>"$d/log"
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
fresh_build "$d/multi-app" "$cc" build --nonfunc "$d/multi"
"$d/multi-app"

rejected=0
reject() { reject_generic "$@"; rejected=$((rejected+1)); }
cp "$d/client" "$d/bad"
patch_bytes "$d/client.bproof" 0 X
reject 8 "$cc" build --cache "$d/client" "$d/provider" -o "$d/rejected"
reject 6 "$cc" audit --strict "$d/client" "$d/provider"
reject 3 "$cc" build "$d/client" "$d/provider" "$d/provider" -o "$d/rejected"

# An exported template and an exported instance of a private template
# need the same contract checks in file, catalog and manifest reports.
cat >"$d/plan" <<'EOF'
(module Plan (export) (import)
  (meta rows (row local x86_64-linux dev))
  (meta source Copies "bad" true))
EOF
contracts() {
    for view in --status --strict; do
        if [ -n "$why" ]; then
            reject 4 "$cc" audit "$view" "$@"
            [ ! -s "$d/out" ]
            grep -Fq "$why" "$d/err"
        else
            "$cc" audit "$view" "$@" >"$d/out"
            grep -Fq 'ensures [proved] (== result x)' "$d/out"
        fi
    done
}
for public in copy pick; do
    for spec in '' '(spec (ensures true))' '(spec (ensures (== result x)))'; do
        cat >"$d/bad" <<EOF
(module Copies (export $public) (import)
  (fn copy (generic T) (params (x T)) T $leaf $spec (body (return x)))
  (instance pick copy u64))
EOF
        case $spec in
            '') why="exported function '$public' is missing" ;;
            *true*) why="trivial or tautological postcondition in '$public'" ;;
            *) why= ;;
        esac
        contracts "$d/bad"
        contracts --std "$d/bad"
        contracts --manifest "$d/plan" --row local
    done
done

# Keep the leaf declarations and literal calls. Inline the callback uses,
# including conditions whose right index mutates the left operand.
iterators=test/blade/generic_iterators.blade
"$cc" fmt "$iterators" >"$d/fmt"
cmp "$iterators" "$d/fmt"
while IFS= read -r line; do
    case $line in
        '  (fn count-if '*) line='  (fn count-above' ;;
        '  (fn any '*) line='  (fn any-above' ;;
        '  (fn fold '*) line='  (fn fold-bits' ;;
        '  (instance '*) continue ;;
        *)
            for t in T A C; do replace " $t" ' u32'; done
            replace '(test ' '(> '
            replace '(above (at ' '(> (at '
            replace '(step ' '(^ ' ;;
    esac
    printf '%s\n' "$line"
done <"$iterators" >"$d/inline"
compare_inline() {
    for mode in build --mode=dev; do
        fresh_build "$d/app" "$cc" "$mode" --nonfunc "$1"
        fresh_build "$d/base" "$cc" "$mode" --nonfunc "$d/inline"
        compare_image "$d/app"
    done
}
compare_inline "$iterators"
tight_bounds() {
    lower_bound "$1" stack <"$2" >"$d/bad"
    reject 8 "$cc" build --nonfunc "$d/bad" -o "$d/rejected"
    lower_bound "$1" steps <"$2" >"$d/bad"
    reject 53 "$cc" build --nonfunc "$d/bad" -o "$d/rejected"
}
for fn in count-if any fold; do tight_bounds "$fn" "$iterators"; done

# A single map with a caller-supplied amount. Exercise every unsigned
# width at the wrap boundaries. Keep the same standalone operations.
map_body() {
    cat <<EOF
  (fn $1 (params (xs (slice $2)) (amount $2) (out (mut-slice $2))) unit
    (uses (read xs) (write out))
    (bounds (stack 40) (steps 44))
    (body (for i 0 2 (body (put out i ($3 (at xs i) amount)))) unit))
EOF
}
maps() {
    params="(params (x $t) (y $t)) $t (bounds (stack 16) (steps 5))"
    cat <<EOF
(module Maps (export main) (import)
  (fn plus $params (body (+ x y)))
  (fn minus $params (body (- x y)))
  (fn times $params (body (* x y)))
EOF
    if [ "$1" = generic ]; then
        map_body 'map (generic T (needs op (params (x T) (y T)) T))' T op
        cat <<EOF
  (instance increase map $t plus)
  (instance decrease map $t minus)
  (instance scale map $t times)
EOF
    else
        map_body increase "$t" +
        map_body decrease "$t" -
        map_body scale "$t" '*'
    fi
    cat <<EOF
  (fn main (params) u64 $cap
    (body (var xs (array $t 2)) (var out (array $t 2))
      (let max ($t 0xffffffffffffffff)) (put xs 0 max) (put xs 1 0)
      (let one ($t 1)) (let zero ($t 0))
      (assert (== (plus max one) 0)) (assert (== (minus zero one) max))
      (assert (== (times max max) 1))
      (call increase xs 1 out)
      (assert (== (at out 0) 0)) (assert (== (at out 1) 1))
      (call decrease xs 1 out)
      (assert (== (at out 0) (- max 1))) (assert (== (at out 1) max))
      (call scale xs max out)
      (assert (== (at out 0) 1)) (assert (== (at out 1) 0)) 0)))
EOF
}
for t in u8 u16 u32 u64; do
    maps generic >"$d/maps"
    maps manual >"$d/inline"
    compare_inline "$d/maps"
    if [ "$t" = u64 ]; then tight_bounds map "$d/maps"; fi
done

# Unlike the ordinary backend, boot must not erase an unresolved template.
code=0
"$bin/lisp0" boot/boot.lisp "$lib" "$run" -o "$d/rejected" >"$d/log" 2>&1 || code=$?
[ "$code" != 0 ]
no_output "$d/rejected"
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
# Reversed parameters and implicit width conversions must keep their meanings.
cat >"$d/fallback" <<EOF
(module Fallback (export main) (import)
  (fn narrow (params (x u8) (y u8)) bool $leaf (body (return (< x y))))
  (fn reversed $args bool $leaf (body (return (< y x))))
  (fn narrow-sum (params (x u8) (y u8)) u8 $leaf (body (+ x y)))
  (fn difference $args u32 $leaf (body (- y x)))
  (fn subtract $args u32 $leaf (body (- x y)))
  (fn increment (params (a (mut-slice u32))) u64 (uses (write a)) $leaf
    (body (put a 0 (+ (at a 0) 1)) 0))
  (fn main (params) u64 $cap
    (body (let x (u32 256)) (let y (u32 1))
      (assert (narrow x y)) (assert (reversed x y))
      (assert (== (narrow-sum x y) 1)) (assert (== (difference y x) 255))
      (var a (array u32 1)) (put a 0 x)
      (assert (== (subtract (at a (increment a)) y) x))
      (assert (== (at a 0) 257)) 0)))
EOF
fresh_build "$d/app" "$cc" build --nonfunc "$d/fallback"
"$d/app"
bad 6 "(fn guarded $args bool $leaf (spec (requires (< x 10)) (ensures (<= result 1)))
       (body (return (> x y))))" "(fn main (params) u64 $cap
       (body (let x (u32 256)) (let y (u32 1)) (return (u64 (guarded x y)))))"
grep -Fq 'Unproved VC: requires main' "$d/err"
bad 21 "$less (fn invalid (params (x bool) (y bool)) bool $cap (body (return (less x y))))"
bad 34 "$less (fn invalid $args bool $cap (body (return (less x))))"
bad 34 "$less (fn invalid $args bool $cap (body (return (less x y x))))"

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
    fresh_build "$d/ct" "$cc" "--mode=$mode" --nonfunc "$d/bad"
    reject 8 "$cc" verify "$d/ct"
    for branch in no yes; do
        case $branch in
            no) expr='(return (< x y))' ;;
            yes) expr='(when (< x y) (body (return true))) (return false)' ;;
        esac
        printf '(module Ct (export main) (import) %s (fn less %s bool %s %s (body %s)) %s)\n' \
            "$ctfn" "$args" "$ct" "$leaf" "$expr" "$entry" >"$d/bad"
        fresh_build "$d/ct" "$cc" "--mode=$mode" --nonfunc "$d/bad"
        if [ "$branch" = no ]; then "$cc" verify "$d/ct"; else reject 8 "$cc" verify "$d/ct"; fi
    done
done
printf 'generic_image_comparisons=%d generic_controls=%d\n' "$comparisons" "$rejected"
