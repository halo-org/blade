#!/bin/sh
# Run the same 1024 three-member schedules in both verified profiles.
case $0 in */*) . "${0%/*}/unit_common.sh" ;; *) . ./unit_common.sh ;; esac
cc=$bin/blade_rel
lib=src/std/system/consensus.blade
test=test/blade/std_consensus.blade
controls=0
audits=0

./check.sh --built "$bin" "$lib" "$test" >"$d/audit"
grep -Fxq 'trust Consensus' "$d/audit"
expect_miss 'unexpected capability in Consensus' grep -E 'linux|[(]axiom ' "$lib"

mutate() { change "$@" <"$lib" >"$d/mutant.blade"; }

# Voter 3 elects a new leader and goes offline. The old leader has one
# unreplicated entry. After a delayed empty heartbeat, acknowledging its
# entire log would commit a different entry on the new leader. That mutant
# passes the local proofs. Only delivery of both the heartbeat and the
# reply should be necessary to expose it.
set -- src/std/testing/*.blade src/std/encoding/io.blade test/property/consensus.blade
./check.sh --built "$bin" "$lib" "$@" >/dev/null
mutate 'AppendReply r.id m.sender r.term index' 'AppendReply r.id m.sender r.term r.used'
printf 'error[E-PROPERTY]: consensus --replay 2 expected=0 actual=1 initial=old:99,leader:1..4 prefix: recv:0 resp:0\n' >"$d/witness"
for mode in --mode=dev build; do
    compiler=$cc
    if [ "$mode" = --mode=dev ]; then compiler=$bin/blade1; fi
    fresh_build "$d/app" "$compiler" "$mode" --nonfunc --invariants "$lib" "$test"
    verify_both 0 "$d/app"
    audits=$((audits + 2))
    "$d/app"

    for source in "$lib" "$d/mutant.blade"; do
        fresh_build "$d/prefix" "$compiler" "$mode" --nonfunc --invariants "$source" "$@"
        verify_both 0 "$d/prefix"
        audits=$((audits + 2))
        if [ "$source" = "$lib" ]; then
            if ! "$d/prefix" >"$d/result" || [ -s "$d/result" ]; then
                cat "$d/result" >&2
                fail 'unexpected prefix counterexample'
            fi
        else
            status 1 "$d/prefix" >"$d/result"
            cmp "$d/witness" "$d/result"
            status 0 "$d/prefix" --replay 1 >"$d/result"
            [ ! -s "$d/result" ]
            status 1 "$d/prefix" --replay 2 >"$d/result"
            cmp "$d/witness" "$d/result"
            status 255 "$d/prefix" >/dev/full
            controls=$((controls + 2))
        fi
    done
done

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
[ "$controls" -eq 26 ]
mutate '(steps 491)' '(steps 490)'
reject --nonfunc 53 'steps budget: raft-receive'
mutate '(stack 496)' '(stack 488)'
reject --nonfunc 8 'CFG peak requires'

# Temporal safety is checked by execution, not the struct proof. These
# mutants still satisfy the local invariants and must reach an assertion.
trap_mutant() {
    mutate "$1" "$2"
    rm -f "$d/bad"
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
