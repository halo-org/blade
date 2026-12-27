#!/bin/sh
# Exercise every site against the same checked build and test as its original.
set -eu
case $0 in */*) . "${0%/*}/../blade/check_common.sh" ;; *) . ../blade/check_common.sh ;; esac
private_build "$@"
set -- src/lex.blade src/parse.blade src/mutate.blade
for program in engine driver; do
    fresh_build "$d/$program" "$cc" build --nonfunc "$@" "test/mutation/$program.blade"
    verify_both 0 "$d/$program"
    fresh_build "$d/$program.dev" "$bin/blade1" --internal-dev --nonfunc "$@" "test/mutation/$program.blade"
    verify_both 0 "$d/$program.dev"
done
"$d/engine"
"$d/engine.dev"

# Change only the link-time visibility of the wc loop. Mutate the original
# file, but let the oracle also run the same body with two or three reads.
test_module() {
    file=$1
    if [ "$src" = examples/wc.blade ]; then
        change '(export app)' '(export app count-input)' <"$file" >"$d/wc.blade"
        file=$d/wc.blade
    fi
}

run_case() {
    src=$1; shift
    test_module "$src"
    # No failures, including infrastructure errors, can count as kills here.
    fresh_build "$d/image" "$cc" build --nonfunc "$file" "$@"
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
        test_module "$d/mutant.blade"
        clear_output "$d/image"
        build=0 tested=0
        "$cc" build --nonfunc "$file" "$@" -o "$d/image" 2>"$d/err" || build=$?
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
    case $src in
        examples/*) expect_miss "$src: mutant survived" grep '^SURVIVED ' "$d/verdicts" ;;
    esac
}

# The bounded Console rejects reads after EOF, even if a mutation deletes
# wc's early return. The split case sandwiches each separator between NULs.
total=0
run_case examples/wc.blade src/std/system/host.blade test/mutation/wc_oracle.blade
grep -q '^compile_rejected .*:constant 1 -> 0$' "$d/verdicts"
grep -q '^test_killed .*:boundary (== b 10) -> (!= b 10)$' "$d/verdicts"
grep -q '^proof_killed .*:return (return width) -> (return 0)$' "$d/verdicts"
grep -q '^test_killed .*:boundary (< b 9) -> (<= b 9)$' "$d/verdicts"
grep -q '^test_killed .*:boundary (> b 13) -> (>= b 13)$' "$d/verdicts"
grep -q '^test_killed .*:boundary (> got 4096) -> (>= got 4096)$' "$d/verdicts"
# Read errors and exhaustion must both be observable, not compilation errors.
expect_output 2 grep -c '^test_killed .*:boolean false -> true$' "$d/verdicts"

run_case examples/meter/meter.blade examples/meter/main.blade
grep -q '^test_killed .*:boolean false -> true$' "$d/verdicts"
grep -q '^proof_killed .*:boundary (>= meter.ticks 100) -> (> meter.ticks 100)$' "$d/verdicts"

cat test/runner/host_replay.fixture test/runner/host_fizzbuzz.fixture >"$d/fizz.blade"
run_case examples/fizzbuzz.blade src/std/system/host.blade src/std/encoding/io.blade src/std/entry/stream.blade \
    src/std/system/host_data.blade src/std/system/host_mem.blade src/std/entry/host_mem.blade "$d/fizz.blade"
# All four output failure exits (number, newline, Fizz, Buzz) return 1.
expect_output 4 grep -c '^test_killed .*:constant 1 -> 0$' "$d/verdicts"

run_case src/std/collections/bytering.blade test/blade/stdlib/std_bytering.blade
grep -q '^test_killed .*:omit-store (put r.buf tail x) -> <omit>$' "$d/verdicts"
grep -q '^proof_killed .*:arithmetic (+ r.size n) -> (- r.size n)$' "$d/verdicts"
grep -q '^SURVIVED .*:boundary (< requested available) -> (<= requested available)$' "$d/verdicts"
printf 'mutation_cases=%d\n' "$total"
