#!/bin/sh
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
bin=${1:-build}
if [ ! -x "$bin/blade_rel" ]; then ./bootstrap.sh "$bin"; fi
d=$(mktemp -d "$bin/btree.XXXXXXXX")
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
lib=src/std/btree.blade
suite=test/blade/std_btree.blade
cc=$bin/blade_rel
./check.sh --built "$bin" "$lib" "$suite" >/dev/null
"$cc" audit "$lib" >"$d/audit"
[ "$(grep '^trust ' "$d/audit")" = 'trust BTrees' ]
if grep -q 'linux' "$lib"; then exit 1; fi

audits=0 controls=0
for mode in --mode=dev build --mode=release; do
    compiler=$cc
    if [ "$mode" = --mode=dev ]; then compiler=$bin/blade1; fi
    "$compiler" "$mode" --invariants --nonfunc "$lib" "$suite" -o "$d/test"
    # build is audited Release. Tuned Release checks execution parity only.
    if [ "$mode" != --mode=release ]; then
        "$bin/blade1" verify "$d/test"
        "$bin/blade_rel" verify "$d/test"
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

# These changes preserve the declared bounds. The differential oracle, not
# the static verifier, must catch the incorrect split, borrowing and scan.
trap_mutant() {
    mutate "$@"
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

printf 'btree_ops=8192 btree_audits=%d btree_controls=%d\n' "$audits" "$controls"
