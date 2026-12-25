#!/bin/sh
set -eu
case $0 in */*) cd "${0%/*}/.." ;; esac
bin=${1:-build/bootstrap}
fixtures=test/blade/nonfunc
tmp=$(mktemp -d "${TMPDIR:-/tmp}/blade-nonfunc.XXXXXXXX")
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

checks=0
for f in "$fixtures"/*.blade; do
    "$bin/blade_rel" fmt "$f" >"$tmp/canonical"
    cmp "$f" "$tmp/canonical"
    checks=$((checks + 1))
done

for mode in dev release; do
    compiler=$bin/blade1
    if [ "$mode" = release ]; then compiler=$bin/blade_rel; fi
    "$compiler" "--mode=$mode" --nonfunc "$fixtures/good.blade" "$fixtures/lib.blade" -o "$tmp/good"
    "$tmp/good"
    "$compiler" --nonfunc "--mode=$mode" "$fixtures/good.blade" "$fixtures/lib.blade" -o "$tmp/reordered"
    cmp "$tmp/good" "$tmp/reordered"
    "$compiler" "--mode=$mode" "$fixtures/good.blade" "$fixtures/lib.blade" -o "$tmp/plain"
    cmp "$tmp/good" "$tmp/plain"
    "$compiler" "--mode=$mode" --nonfunc "$fixtures/guarded-for.blade" "$fixtures/lib.blade" -o "$tmp/guarded"
    "$tmp/guarded"
    checks=$((checks+1))
    # Direct checks every declaration, not just functions reachable from main.
    for module in src/arena.blade src/std/*.blade; do
        entry=entry
        set -- "$module"
        case $module in
            src/std/sort.blade) entry=sort ;;
            src/std/hmac.blade) set -- "$@" src/std/ct.blade src/std/sha256.blade ;;
            src/std/hkdf.blade) set -- "$@" src/std/ct.blade src/std/sha256.blade src/std/hmac.blade ;;
        esac
        "$compiler" --nonfunc "--mode=$mode" "$@" "$fixtures/$entry.blade" -o "$tmp/strict"
        "$compiler" "--mode=$mode" "$@" "$fixtures/$entry.blade" -o "$tmp/control"
        cmp "$tmp/strict" "$tmp/control"
        checks=$((checks+1))
        if [ "$entry" = sort ]; then
            "$tmp/strict"
            checks=$((checks+1))
        fi
    done
    "$compiler" "--mode=$mode" --nonfunc src/arena.blade src/lex.blade src/parse.blade \
        src/std/*.blade "$fixtures/frontend.blade" -o "$tmp/frontend"
    "$tmp/frontend"
    checks=$((checks+1))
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
    for case in missing growing escape shadow wrap mutate-index wrong-rank unguarded guarded-rank; do
        reject "$case" 51 'unproved decreases'
    done
    for case in heap product dynamic guarded-product; do reject "$case" 52 'heap budget'; done
    for case in steps overflow recursion-cost header-call; do reject "$case" 53 'steps budget'; done
    reject cycle 54 'recursive call cycle'
    for case in stagnant overshoot recurse; do reject "$case" 55 'decreases certificate rejected'; done
    # Newer Direct versions resolve declared functions before builtins and
    # support raw syscalls. These examples compile when strict mode is off.
    for case in shadow-call raw-heap unknown-syscall heap-changed heap-inside \
        heap-shadowed heap-short heap-sibling; do
        "$compiler" "--mode=$mode" "$fixtures/$case.blade" -o "$tmp/plain"
        reject "$case" 52 'heap budget'
    done
    # Ordinary, strict and cached builds have the same proof stream. Reuse a
    # single module pair in both flag orders, including a warm ordinary build.
    "$compiler" fmt "$fixtures/good.blade" >"$tmp/app.blade"
    "$compiler" fmt "$fixtures/lib.blade" >"$tmp/lib.blade"
    cached() {
        "$compiler" "--mode=$mode" "$@" "$tmp/app.blade" "$tmp/lib.blade" \
            -o "$tmp/replay" 2>"$tmp/cache-log"
        cmp "$tmp/good" "$tmp/replay"
        IFS= read -r message <"$tmp/cache-log"
        case $message in
            'cache hit: '*) ;;
            *) printf 'expected cache hit, got %s\n' "$message" >&2; exit 1 ;;
        esac
    }
    "$compiler" "--mode=$mode" --cache "$tmp/app.blade" "$tmp/lib.blade" \
        -o "$tmp/replay" 2>"$tmp/cache-log"
    cmp "$tmp/good" "$tmp/replay"
    cached --nonfunc --cache
    cached --cache --nonfunc
    cached --cache
    code=0
    "$compiler" --cache --nonfunc "--mode=$mode" --nonfunc "$tmp/app.blade" "$tmp/lib.blade" \
        -o "$tmp/rejected" 2>"$tmp/err" || code=$?
    [ "$code" = 1 ] && [ ! -e "$tmp/rejected" ] || exit 1
    # A warm proof cache is not permission to bypass the stricter profile.
    "$compiler" fmt "$fixtures/heap.blade" >"$tmp/app.blade"
    "$compiler" "--mode=$mode" --cache "$tmp/app.blade" "$tmp/lib.blade" \
        -o "$tmp/plain" 2>"$tmp/cache-log"
    code=0
    "$compiler" "--mode=$mode" --cache --nonfunc "$tmp/app.blade" "$tmp/lib.blade" \
        -o "$tmp/rejected" 2>"$tmp/err" || code=$?
    [ "$code" = 52 ] && [ ! -e "$tmp/rejected" ] || exit 1
    # Count rejections, native program exits, byte comparisons, cache hits
    # and the warm-cache rejection (not compilation or timing samples).
    checks=$((checks + count + 2 + 4 + 4 + 3 + 2))
    printf '%s: 5 native programs, 4 rank claims, %s rejected modules\n' "$mode" "$count"
done
printf 'nonfunc_checks=%s\n' "$checks"
