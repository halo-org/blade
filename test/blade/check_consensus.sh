#!/bin/sh
# Run the same 1024 three-member schedules in both verified profiles.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
bin=${1:-build}
if [ ! -x "$bin/blade_rel" ]; then ./bootstrap.sh "$bin"; fi
cc=$bin/blade_rel
lib=src/std/consensus.blade
test=test/blade/std_consensus.blade
d=$(mktemp -d "$bin/consensus.XXXXXXXX")
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
controls=0
audits=0

./check.sh --built "$bin" "$lib" "$test" >"$d/audit"
grep -Fxq 'trust Consensus' "$d/audit"
if grep -E 'linux|[(]axiom ' "$lib"; then exit 1; fi
for mode in --mode=dev build; do
    compiler=$cc
    if [ "$mode" = --mode=dev ]; then compiler=$bin/blade1; fi
    "$compiler" "$mode" --nonfunc --invariants "$lib" "$test" -o "$d/app"
    "$bin/blade1" verify "$d/app"
    "$cc" verify "$d/app"
    audits=$((audits + 2))
    "$d/app"
done

mutate() {
    hits=0
    while IFS= read -r line; do
        case $line in
            *"$1"*) line=${line%%"$1"*}$2${line#*"$1"}; hits=$((hits + 1)) ;;
        esac
        printf '%s\n' "$line"
    done <"$lib" >"$d/mutant.blade"
    [ "$hits" -eq 1 ] || { echo "expected one mutation: $1" >&2; exit 1; }
}

reject() {
    rm -f "$d/bad"
    status=0
    "$cc" build "$1" "$d/mutant.blade" "$test" -o "$d/bad" 2>"$d/error" || status=$?
    if [ "$status" -ne "$2" ] || [ -e "$d/bad" ]; then
        cat "$d/error" >&2
        echo "$1: expected rejection $2, got $status" >&2
        exit 1
    fi
    if [ -n "$3" ]; then grep -Fq "$3" "$d/error"; fi
    controls=$((controls + 1))
}

# Remove every proof guard separately. Both flags must reject the actual
# constructor or store before publishing an image.
while IFS= read -r line; do
    case $line in
        '  (fn '*) name=${line#*fn }; fn=${name%% *} ;;
        *'(assert '*)
            mutate "$line" ''
            for flag in --invariants --nonfunc; do
                reject "$flag" 6 "Unproved VC: struct invariant $fn:"
            done ;;
    esac
done <"$lib"
[ "$controls" -eq 22 ]
mutate '(steps 491)' '(steps 490)'
reject --nonfunc 53 'steps budget: raft-receive'
mutate '(stack 504)' '(stack 496)'
reject --nonfunc 8 ''

# Temporal safety is checked by execution, not the struct proof. These
# mutants still satisfy the local invariants and must reach an assertion.
trap_mutant() {
    mutate "$1" "$2"
    "$cc" build --nonfunc "$d/mutant.blade" "$test" -o "$d/bad"
    status=0
    "$d/bad" || status=$?
    [ "$status" -eq 255 ] || { echo "missed mutation: $1" >&2; exit 1; }
    controls=$((controls + 1))
}
trap_mutant '(!= r.vote m.sender)' '(== r.vote m.sender)'
trap_mutant '(< m.prev last)' '(> m.prev last)'
trap_mutant '(set! r.vote r.id)' '(set! r.vote 0)'
trap_mutant '(== m.ok 0)' '(== m.ok 2)'
trap_mutant '(== (log-term r index) r.term)' '(<= (log-term r index) r.term)'
trap_mutant '(extend r m.stamp m.value)' '(extend r m.stamp m.stamp)'
trap_mutant '(== m.term r.term) (append-prefix r m)' '(<= m.term r.term) (append-prefix r m)'

printf 'consensus_ticks=262144 consensus_audits=%d consensus_controls=%d\n' "$audits" "$controls"
