#!/bin/sh
case $0 in */*) . "${0%/*}/unit_common.sh" ;; *) . ./unit_common.sh ;; esac
lib=src/std/collections/btree.blade
suite=test/blade/std_btree.blade
cc=$bin/blade_rel
./check.sh --built "$bin" "$lib" "$suite" >/dev/null
"$cc" audit "$lib" >"$d/audit"
expect_output 'trust BTrees' grep '^trust ' "$d/audit"
expect_miss 'unexpected linux dependency in BTrees' grep -q 'linux' "$lib"

. test/blade/opaque.sh
open_record BTree BTreeState <"$lib" >"$d/open.blade"
private_record "$cc" "$lib" "$d/open.blade" BTrees BTree \
    '(var buf (array u64 560)) (var obj BTree (btree-init buf))' leaves '(BTree buf 0 1 1)'

# Only the layout oracle sees the unsealed copy. Reuse the same stream
# of mutations, checking the physical directory after each one.
change '(import BTrees)' '(import BTrees TreeLayout)' <"$suite" >"$d/one"
change '(call queries m t key)' '(call structure t) (call queries m t key)' <"$d/one" >"$d/two"
change '(assert (== (btree-len t) (btree-capacity)))' '(assert (== t.leaves 16))' <"$d/two" >"$d/three"
change '(assert (== (btree-len t) 0))' '(assert (== t.leaves 1)) (assert (== (btree-len t) 0))' <"$d/three" >"$d/layout.blade"
audits=0 controls=5
for mode in --mode=dev build --mode=release; do
    rm -f "$d/test"
    compiler=$cc
    if [ "$mode" = --mode=dev ]; then compiler=$bin/blade1; fi
    "$compiler" "$mode" --invariants --nonfunc "$lib" "$suite" -o "$d/test"
    fresh_build "$d/plain" "$compiler" "$mode" --invariants --nonfunc "$d/open.blade" "$suite"
    cmp "$d/test" "$d/plain"
    fresh_build "$d/internal" "$compiler" "$mode" --invariants --nonfunc \
        "$d/open.blade" test/blade/btree_layout.blade "$d/layout.blade"
    "$d/internal"
    # build is audited Release. Tuned Release checks execution parity only.
    if [ "$mode" != --mode=release ]; then
        verify_both 0 "$d/test"
        audits=$((audits + 2))
    fi
    "$d/test"
done

# Change exactly one site in one function, using only shell builtins.
mutate() {
    fn= matches=0
    while IFS= read -r line; do
        case $line in '  (fn '*) name=${line#*fn }; fn=${name%% *} ;; esac
        case $fn:$line in
            "$1":*"$2"*)
                line=${line%%"$2"*}$3${line#*"$2"}
                matches=$((matches + 1)) ;;
        esac
        printf '%s\n' "$line"
    done <"$lib" >"$d/mutant.blade"
    [ "$matches" -eq 1 ]
}
reject() {
    status=0
    "$cc" build "$1" "$d/mutant.blade" "$suite" -o "$d/bad" 2>"$d/error" || status=$?
    [ "$status" -eq "$2" ] && [ ! -e "$d/bad" ] || exit 1
    controls=$((controls + 1))
}

# Preservation is checked by the two flags, not by counting audit clauses.
invariant() {
    mutate "$1" "$2" "${3-}"
    for flag in --invariants --nonfunc; do
        reject "$flag" 6
        grep -Fq "Unproved VC: struct invariant $1:" "$d/error"
    done
}
invariant btree-init '(assert (== (len pool) 560))'
invariant leaf-at '(assert (< n 16))'
invariant insert-entry '(assert (< node.count 16))'
invariant delete-entry '(assert (> node.count 0))'
invariant split '(assert (< t.leaves 16))'
invariant split '(set! t.height 2)' '(set! t.height 3)'
invariant release-leaf '(assert (> t.leaves 1))'
invariant release-leaf '(set! t.height 1)' '(set! t.height 0)'
invariant balance '(assert (<= total 15))'
invariant btree-insert '(assert (< t.size 128))'
invariant btree-remove '(assert (> t.size 0))'

mutate btree-insert '(steps 1849)' '(steps 1848)'
reject --nonfunc 53
grep -Fxq 'steps budget: btree-insert' "$d/error"
mutate btree-insert '(stack 360)' '(stack 352)'
reject --nonfunc 8
grep -Fq 'CFG peak requires' "$d/error"

# These changes preserve the declared bounds. The differential oracle, not
# the static verifier, must catch the incorrect split, borrowing and scan.
trap_mutant() {
    mutate "$@"
    rm -f "$d/wrong"
    "$cc" build --nonfunc "$d/mutant.blade" "$suite" -o "$d/wrong"
    status=0
    "$d/wrong" || status=$?
    [ "$status" -eq 255 ]
    controls=$((controls + 1))
}
trap_mutant split '(set! right.count 8)' '(set! right.count 7)'
trap_mutant balance '(call delete-entry right 0)' '(call delete-entry right 1)'
trap_mutant balance '(call insert-entry right 0' '(call insert-entry right 1'
trap_mutant btree-range '(> key hi)' '(>= key hi)'

# The benchmark only checks lookups before deletion and an empty final tree.
# Check all intermediate trees against a bitmap, including internal deletes.
expose ../bench/blade/btree_ops 'allocate insert erase lookup'
cat >"$d/erase.blade" <<'BLADE'
(module Erase (export main) (import BTreeOps)
  (fn trial (params (start u64) (stride u64)) unit
    (bounds (stack 16384) (steps 2000000000))
    (body
      (var t Tree)
      (var pool (array Node 80))
      (var gone (array bool 513))
      (set! t.root (allocate (ref t) pool))
      (for i 1 513 (body (call insert (ref t) pool (u32 i))))
      (for i 0 512 (body
        (let key (+ 1 (& (+ start (* i stride)) 511)))
        (assert (not (at gone key)))
        (put gone key true)
        (let root (ref (at pool t.root)))
        (call erase pool root (u32 key))
        (when (== root.n 0) (body (set! t.root (at root.child 0))))
        (for j 1 513 (body
          (let want (select (at gone j) (u32 0) (u32 j)))
          (assert (== (lookup pool t.root (u32 j)) want))))))
      (assert (== t.root 0))
      (return unit)))
  (fn main (params) u64 (bounds (stack 32768) (steps 7000000000))
    (body
      (call trial 0 1)
      (call trial 511 511)
      (call trial 73 239)
      (return 0))))
BLADE
lib=$d/btree_ops.blade
probe() {
    "$cc" "$1" "$2" "$d/erase.blade" bench/blade/lib/random64.blade \
        bench/blade/lib/fold.blade -o "$d/probe"
}
probe --mode=release "$lib"
"$d/probe"
probe build "$lib"
verify_both 0 "$d/probe"
audits=$((audits + 2))
"$d/probe"
mutate erase '(at p.key (- p.n 1))' '(at p.key 0)'
probe build "$d/mutant.blade"
status 255 "$d/probe"
controls=$((controls + 1))

printf 'btree_ops=8192 btree_audits=%d btree_controls=%d\n' "$audits" "$controls"
