#!/bin/sh
# App -> Join -> Left, Right -> Leaf. Only Left also imports Salt.
set -efu
case $0 in */*) . "${0%/*}/check_common.sh" ;; *) . ./check_common.sh ;; esac
check_root
bin=${1:-build}
cc=$bin/blade_rel
check_workspace "$bin/cache-dag.XXXXXXXX"
"$cc" fmt test/blade/cache_dag.blade >"$d/fmt"
cmp test/blade/cache_dag.blade "$d/fmt"
fresh_build "$d/records" "$cc" --mode=release test/blade/support.blade test/blade/cache_dag.blade

# number has a single return, so callers can specialize its body. Conversely,
# the bound on offset must come from a verified postcondition, not the body.
leaf() {
    cat >"$d/Leaf" <<BLADE
(module Leaf (export number) (import)
  (fn number (params) u64 (bounds (stack 64) (steps 256))
    (body (return $1))))
BLADE
}
salt() {
    cat >"$d/Salt" <<BLADE
(module Salt (export offset) (import)
  (fn offset (params) u64 (bounds (stack 64) (steps 256))
    (spec (ensures (< result $1)))
    (body (let n $2) (return n))))
BLADE
}
cat >"$d/Left" <<'BLADE'
(module Left (export left) (import Leaf Salt)
  (fn stripe (params (n u64) (m u64)) u64
    (bounds (stack 128) (steps 512))
    (spec (requires (< n 8) (< m 4)) (ensures (< result 4)))
    (body (when (== n 0) (body (return 0))) (return m)))
  (fn left (params) u64
    (bounds (stack 256) (steps 1024))
    (spec (ensures (< result 4)))
    (body (let index (stripe (number) (offset))) (return index))))
BLADE
right() {
    cat >"$d/Right" <<BLADE
(module Right (export right) (import Leaf)
  (fn right (params) u64
    (bounds (stack 256) (steps $1))
    (spec (ensures (< result 4)))
    (body (let n (number)) (when (< n 4) (body (return 1))) (return 2))))
BLADE
}
join() {
    first=$1 second=$2
    cat >"$d/Join" <<BLADE
(module Join (export joined) (import $1 $2)
  (fn lookup (params (i u64)) u8
    (bounds (stack 128) (steps 512))
    (spec (requires (< i 4)) (ensures (<= result 255)))
    (body (let text "abcd") (return (at text i))))
  (fn joined (params) u64
    (bounds (stack 512) (steps 4096))
    (body (return (^ (lookup (left)) (lookup (right)))))))
BLADE
}
cat >"$d/App" <<'BLADE'
(module App (export main) (import Join)
  (fn main (params) u64 (bounds (stack 1024) (steps 65536))
    (body (return (| (joined) 64)))))
BLADE

fail() {
    printf 'cache DAG (%s, %s): %s\n' "$mode" "$order" "$*" >&2
    cat "$d/log" >&2
    exit 1
}
plan=
compile() {
    if [ -n "$plan" ]; then
        set -- "$@" --manifest "$plan" --row dense
    else
        for name in $order; do set -- "$@" "$d/$name"; done
    fi
    fresh_build "$d/image" "$cc" "$mode" "$@" 2>"$d/log"
}
inspect() {
    "$d/records" "$profile" "$2" <"$d/$1.biface" 3<"$d/$1.bproof" || fail "records for $1"
}
# Arguments after the expected exit code are the complete set of misses.
# Match the ordered per-module log, not just totals for this build.
check_image() {
    want=$1; shift
    compile || fail 'uncached build'
    cp "$d/image" "$d/plain"
    compile --cache || fail 'cached build'
    cmp "$d/plain" "$d/image" || fail 'cached ELF differs'
    rc=0
    "$d/image" || rc=$?
    [ "$rc" = "$want" ] || fail "exit $rc, expected $want"
    for name in $order; do
        case " $* " in *" $name "*) state=miss ;; *) state=hit ;; esac
        printf 'cache %s: %s/%s\n' "$state" "$d" "$name"
    done >"$d/expected"
    cmp "$d/expected" "$d/log" || fail "expected misses: $*"
}
parity() {
    check_image "$@"
    inspect Leaf 0
    inspect Salt 0
    inspect Left 2 4<"$d/Leaf.biface" 5<"$d/Salt.biface"
    inspect Right 1 4<"$d/Leaf.biface"
    inspect Join 2 4<"$d/$first.biface" 5<"$d/$second.biface"
    inspect App 1 4<"$d/Join.biface"
    matches=$((matches+1))
}
invalid() {
    for opt in '' --cache; do
        rc=0
        compile $opt || rc=$?
        [ "$rc" = 6 ] && no_output "$d/image" && grep -Fq "Unproved VC: $1:" "$d/log" ||
            fail "$opt expected $1, exit $rc"
    done
    rejected=$((rejected+1))
}
flip() {
    file=$d/$1.$2
    cp "$file" "$d/saved"
    shift 2
    for pos do
        "$d/records" flip "$pos" <"$d/saved" >"$file"
        rc=0
        compile --cache || rc=$?
        [ "$rc" = 8 ] && no_output "$d/image" && grep -Fxq "Invalid cache pair: ${file%.*}" "$d/log" ||
            fail "$file byte $pos, exit $rc"
        flips=$((flips+1))
    done
    cp "$d/saved" "$file"
}

all='App Join Left Right Salt Leaf'
matches=0 rejected=0 flips=0
for mode in --mode=dev --mode=release --mode=trace build; do
    case $mode in
        --mode=dev) profile=0 ;;
        --mode=release) profile=1 ;;
        --mode=trace) profile=2 ;;
        build) profile=3 ;;
    esac
    leaf 3
    salt 4 1
    right 512
    join Left Right
    order=$all
    if [ "$profile" = 2 ]; then
        # Obsolete mode keys must not turn a corrupt pair into a miss.
        flip Join biface 52
        flip Left bproof 74
    fi
    parity 64 $all
    order='Leaf Salt Right Left Join App'
    parity 64
    order='Right App Salt Join Leaf Left'
    parity 64

    leaf 8
    invalid 'requires left'
    leaf 3
    parity 64
    leaf 4
    parity 65 App Join Left Right Leaf
    parity 65

    # Opaque implementation changes the program but not the interface.
    cp "$d/Salt.biface" "$d/api"
    salt 4 2
    parity 64 Salt
    cmp "$d/api" "$d/Salt.biface"

    # Invalid edits must not replace the last good cache. Restoring the
    # original source after each rejection must give six hits.
    salt 4 4
    invalid 'ensures offset'
    salt 4 2
    parity 64
    salt 8 2
    invalid 'requires left'
    salt 4 2
    parity 64
    salt 3 2
    parity 64 App Join Left Salt
    right 513
    parity 64 App Join Right
    join Right Left
    parity 64 App Join
    order=$all
    parity 64
    leaf '(+ 2 2)'
    parity 64 App Join Left Right Leaf
    parity 64

    if [ "$profile" = 1 ]; then
        # Flip magic, metadata, payload and trailer, one bit at a time.
        for module in $all; do
            bytes=$(wc -c <"$d/$module.biface")
            flip "$module" biface 0 18 19 20 $((bytes - 1))
            bytes=$(wc -c <"$d/$module.bproof")
            flip "$module" bproof 0 8 40 72 74 $((bytes - 1))
        done
        parity 64
    fi
done

# main waits on three successive rounds. A let keeps each result opaque
# to callers until its postcondition has been checked.
mode=build
order=Posts
post() {
    printf '(fn %s (params) u64 (bounds (stack 512) (steps 1024)) (spec (ensures (== result %s))) (body (let n %s) (return n)))' "$1" "$2" "$3"
}
posts() {
    printf '(module Posts (export main) (import) %s %s %s %s)\n' "$@" >"$d/Posts"
}
one=$(post one 1 1)
two=$(post two 2 '(+ (one) 1)')
three=$(post three 3 '(+ (two) 1)')
main=$(post main 6 '(+ (one) (two) (three))')
for direction in forward reverse; do
    if [ "$direction" = forward ]; then
        posts "$one" "$two" "$three" "$main"
    else
        posts "$main" "$three" "$two" "$one"
    fi
    check_image 6 Posts
    cp "$d/Posts.bproof" "$d/fixed"
    check_image 6
    cmp "$d/fixed" "$d/Posts.bproof"
    matches=$((matches+1))
done
cycle=$(post two 2 '(three)')
posts "$one" "$cycle" "$three" "$main"
invalid 'ensures two'
posts "$main" "$three" "$two" "$one"
check_image 6

# A manifest permits all 64 slots. All consumers wait on the last (bit 63).
mode=--mode=release
imports= order= i=0
while [ "$i" -lt 63 ]; do
    printf '(module M%s (export) (import%s) (type T%s u64))\n' "$i" "$imports" "$i" >"$d/M$i"
    imports="$imports M$i"
    order="M$i $order"
    i=$((i + 1))
done
cat >"$d/Root" <<BLADE
(module Root (export main) (import$imports)
  (fn main (params) u64 (bounds (stack 64) (steps 64)) (body (return 42))))
BLADE
order="Root $order"
plan=$d/plan
{
    echo '(module Plan (export) (import) (meta rows (row dense x86_64-linux release))'
    for name in $order; do printf '  (meta source %s "%s" true)\n' "$name" "$name"; done
    echo ')'
} >"$plan"
check_image 42 $order
check_image 42

# Make progress on independent rows but not the cycle.
plan=
order="M1 M0 $all"
echo '(module M0 (export) (import M1) (type T0 u64))' >"$d/M0"
rc=0
compile --cache || rc=$?
[ "$rc" = 8 ] && no_output "$d/image" && grep -Fq 'Cyclic module imports' "$d/log" ||
    fail "expected cycle, exit $rc"
printf 'dag_matches=%d dag_vc_controls=%d dag_bit_flips=%d\n' "$matches" "$rejected" "$flips"
