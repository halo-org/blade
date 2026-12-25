#!/bin/sh
set -eu
case $0 in */*) cd "${0%/*}/.." ;; esac
bin=${1:-build/bootstrap}
fixtures=test/blade/nonfunc
tmp=${TMPDIR:-/tmp}/blade-nonfunc-$$
mkdir "$tmp"
trap 'rm -rf "$tmp"' EXIT

reject() {
    status=0
    "$compiler" "--mode=$mode" --nonfunc "$fixtures/$1.blade" "$fixtures/lib.blade" \
        -o "$tmp/rejected" 2>"$tmp/err" || status=$?
    IFS= read -r message <"$tmp/err" || message=missing
    if [ "$status" != "$2" ] || [ -f "$tmp/rejected" ]; then
        printf '%s: expected %s, got %s: %s\n' "$1" "$2" "$status" "$message" >&2
        exit 1
    fi
    case $message in
        "$3: "?*) ;;
        *) printf '%s: wrong diagnostic: %s\n' "$1" "$message" >&2; exit 1 ;;
    esac
    count=$((count+1))
}

for mode in dev release; do
    compiler=$bin/blade1
    if [ "$mode" = release ]; then compiler=$bin/blade_rel; fi
    "$compiler" "--mode=$mode" --nonfunc "$fixtures/good.blade" "$fixtures/lib.blade" -o "$tmp/good"
    "$tmp/good"
    "$compiler" "--mode=$mode" "$fixtures/good.blade" "$fixtures/lib.blade" -o "$tmp/plain"
    cmp "$tmp/good" "$tmp/plain"
    # Positivity is mandatory even without --nonfunc. Neither gate may
    # truncate a previously published executable on a failed recompile.
    for case in nested heap; do
        code=0
        if [ "$case" = nested ]; then
            "$compiler" "--mode=$mode" "$fixtures/$case.blade" -o "$tmp/good" 2>"$tmp/err" || code=$?
            [ "$code" = 50 ]
        else
            "$compiler" "--mode=$mode" --nonfunc "$fixtures/$case.blade" "$fixtures/lib.blade" \
                -o "$tmp/good" 2>"$tmp/err" || code=$?
            [ "$code" = 52 ]
        fi
        cmp "$tmp/good" "$tmp/plain"
    done
    "$compiler" "--mode=$mode" "$fixtures/claims.blade" src/lex.blade src/parse.blade \
        src/check.blade src/mir.blade src/vcgen.blade src/kernel.blade src/solver.blade -o "$tmp/claims"
    "$tmp/claims"
    count=0
    for case in negative nested alias inline; do reject "$case" 50 'non-positive recursive type'; done
    for case in missing growing escape shadow wrap mutate-index wrong-rank unguarded; do
        reject "$case" 51 'unproved decreases'
    done
    for case in heap product dynamic; do reject "$case" 52 'heap budget'; done
    for case in steps overflow recursion-cost; do reject "$case" 53 'steps budget'; done
    reject cycle 54 'recursive call cycle'
    for case in stagnant overshoot recurse; do reject "$case" 55 'decreases certificate rejected'; done
    printf '%s: 2 native programs, 4 rank claims, %s rejected modules\n' "$mode" "$count"
done
