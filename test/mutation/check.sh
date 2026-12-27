#!/bin/sh
# Exercise every site against the same checked build and test as its original.
set -eu
case $0 in */*) . "${0%/*}/../blade/check_common.sh" ;; *) . ../blade/check_common.sh ;; esac
private_build "$@"
set -- src/lex.blade src/parse.blade src/mutate.blade
for program in engine driver; do
    fresh_build "$d/$program" "$cc" build --nonfunc "$@" "test/mutation/$program.blade"
    verify_both 0 "$d/$program"
    fresh_build "$d/$program.dev" "$bin/blade1" --mode=dev --nonfunc "$@" "test/mutation/$program.blade"
    verify_both 0 "$d/$program.dev"
done
"$d/engine"
"$d/engine.dev"

run_case() {
    src=$1; shift
    # No failures, including infrastructure errors, can count as kills here.
    fresh_build "$d/image" "$cc" build --nonfunc "$src" "$@"
    "$cc" verify "$d/image"
    "$d/image"
    "$d/driver" "$src" <"$src" >"$d/list"
    "$d/driver.dev" "$src" <"$src" >"$d/dev-list"
    cmp "$d/list" "$d/dev-list"
    : >"$d/verdicts"
    next=1
    while IFS=' ' read -r index edit; do
        [ "$index" = "$next" ]
        next=$((next+1))
        "$d/driver" "$src" "$index" <"$src" >"$d/mutant.blade"
        expect_miss "unchanged: $edit" cmp -s "$src" "$d/mutant.blade"
        "$cc" core "$d/mutant.blade"
        clear_output "$d/image"
        build=0 tested=0
        "$cc" build --nonfunc "$d/mutant.blade" "$@" -o "$d/image" 2>"$d/err" || build=$?
        if [ "$build" = 0 ]; then
            "$cc" verify "$d/image"
            "$d/image" || tested=$?
        else
            no_output "$d/image"
            case $build in
                6) grep -Fq 'Unproved VC:' "$d/err" ;;
                *) grep -Fq 'error[E' "$d/err" || { cat "$d/err" >&2; exit 1; } ;;
            esac
        fi
        case $build:$tested in
            0:0) expected=SURVIVED ;;
            0:255) expected=test_killed ;;
            6:0) expected=proof_killed ;;
            4:0|53:0) expected=compile_rejected ;;
            *) echo "unexpected status $build:$tested: $edit" >&2; exit 1 ;;
        esac
        row=$("$d/driver" "$src" "$index" "$build" "$tested" <"$src")
        [ "$row" = "$expected $index $edit" ] || { echo "wrong verdict: $row" >&2; exit 1; }
        printf '%s\n' "$row" >>"$d/verdicts"
    done <"$d/list"
    total=$((total+next-1))
    cat "$d/verdicts"
}

# The bounded Console rejects reads after EOF, even if a mutation deletes
# wc's early return. The CR boundary survives this input but not all inputs.
total=0
run_case examples/wc.blade src/std/host.blade test/mutation/wc_oracle.blade
grep -q '^compile_rejected .*:constant 1 -> 0$' "$d/verdicts"
grep -q '^test_killed .*:boundary (== b 10) -> (!= b 10)$' "$d/verdicts"
grep -q '^proof_killed .*:return (return width) -> (return 0)$' "$d/verdicts"
grep -q '^SURVIVED .*:boundary (> b 13) -> (>= b 13)$' "$d/verdicts"
run_case src/std/bytering.blade test/blade/std_bytering.blade
grep -q '^test_killed .*:omit-store (put r.buf tail x) -> <omit>$' "$d/verdicts"
grep -q '^proof_killed .*:arithmetic (+ r.size n) -> (- r.size n)$' "$d/verdicts"
grep -q '^SURVIVED .*:boundary (< requested available) -> (<= requested available)$' "$d/verdicts"
printf 'mutation_cases=%d\n' "$total"
