#!/bin/sh
# Exercise the native, multi-file proof gate on both self-hosted compilers.
set -eu
export LC_ALL=C
case $0 in */*) cd "${0%/*}/../.." ;; esac
boot=${1:-build}
cases=test/multimodule
tmp=$(mktemp -d "$boot/proofs.XXXXXXXX")
trap 'rm -rf "$tmp"' 0
trap 'exit 1' HUP INT TERM
checks=0
controls=0
flips=0

reject() {
    reason=$1; shift
    status=0
    "$@" -o "$tmp/rejected" 2>"$tmp/error" || status=$?
    if [ "$status" -ne 6 ] || [ -e "$tmp/rejected" ] ||
       ! grep -Fq "Unproved VC: $reason " "$tmp/error"; then
        while IFS= read -r line; do printf '%s\n' "$line" >&2; done <"$tmp/error"
        printf 'Expected rejection (%s), got exit %d: %s\n' "$reason" "$status" "$*" >&2
        exit 1
    fi
    controls=$((controls + 1))
}

# Tamper *after* Solver's internal replay, leaving Direct's independent
# verification as the only check between this result and publication.
changed=0
while IFS= read -r line; do
    case $line in
        *'(return 4)))')
            printf '%s\n' '              (when (> (field v kind) 10) (body (put cert 1 0)))'
            changed=$((changed + 1)) ;;
    esac
    printf '%s\n' "$line"
done <src/solver.blade >"$tmp/solver.blade"
[ "$changed" -eq 1 ]
set --
for file in src/*.blade; do
    if [ "$file" = src/solver.blade ]; then file=$tmp/solver.blade; fi
    set -- "$@" "$file"
done
"$boot/blade1" --mode=dev "$@" -o "$tmp/tampered"

# Keep sidecars out of the fixture directory. List the facade first, then
# replay with both libraries before it in the input order.
cp "$cases/facade.blade" "$cases/bounds.blade" "$cases/checked.blade" "$tmp"
for mode in dev release; do
    case $mode in dev) compiler=$boot/blade1 ;; release) compiler=$boot/blade_rel ;; esac
    lib=$cases/checked.blade
    "$compiler" --mode="$mode" "$lib" "$cases/good.blade" -o "$tmp/good"
    status=0
    "$tmp/good" || status=$?
    [ "$status" -eq 42 ]
    checks=$((checks + 1))
    "$compiler" --mode="$mode" src/arena.blade src/lex.blade src/parse.blade \
        src/check.blade src/mir.blade src/vcgen.blade src/solver.blade src/kernel.blade \
        "$cases/corrupt.blade" -o "$tmp/corrupt"
    "$tmp/corrupt"
    # One valid replay, all 256 one-bit flips, then a changed interval
    # checked against the original certificate and the solver.
    checks=$((checks + 1))
    flips=$((flips + 256))
    controls=$((controls + 2))
    set -- "$tmp/facade.blade" "$tmp/bounds.blade" "$tmp/checked.blade"
    "$compiler" --mode="$mode" --cache "$@" -o "$tmp/cold" 2>"$tmp/log"
    "$compiler" --mode="$mode" --cache "$2" "$3" "$1" -o "$tmp/warm" 2>"$tmp/log"
    [ "$(grep -c '^cache hit: ' "$tmp/log")" -eq 3 ]
    for image in cold warm; do
        status=0
        "$tmp/$image" || status=$?
        [ "$status" -eq 42 ]
        checks=$((checks + 1))
    done
    for fixture in bad-return fallthrough circular-post opaque-post vacuous-post                    different-slice loose-index shifted-index distinct-results; do
        case $fixture in
            bad-return|fallthrough|circular-post) reason=ensures ;;
            distinct-results) reason=arithmetic ;;
            opaque-post|vacuous-post|different-slice) reason=requires ;;
            loose-index|shifted-index) reason='slice index' ;;
        esac
        reject "$reason" "$compiler" --mode="$mode" "$cases/$fixture.blade" "$lib" "$cases/bounds.blade"
    done
    for fixture in requires unknown preindex ensures index write divisor overflow shift range init step rank; do
        case $fixture in
            requires|unknown|preindex) reason=requires ;;
            ensures) reason=ensures ;;
            index|write) reason='slice index' ;;
            divisor|overflow|shift|range) reason=arithmetic ;;
            init) reason='invariant entry' ;;
            step) reason='invariant step' ;;
            rank) reason=decreases ;;
        esac
        reject "$reason" "$compiler" --mode="$mode" "$cases/$fixture.blade" "$lib"
    done
    for expr in '(/ (argc) 0)' '(>> (argc) 64)'; do
        printf '%s\n' "(module Demo (export main) (import)
          (fn main (params) u64 (uses linux) (bounds (stack 64) (heap 0) (steps 64))
            (body (return $expr))))" >"$tmp/static.blade"
        reject arithmetic "$compiler" --mode="$mode" "$tmp/static.blade"
    done
    reject 'certificate replay' "$tmp/tampered" --mode="$mode" "$lib" "$cases/good.blade"
done
printf 'checks=%d controls=%d cert_flips=%d\n' "$checks" "$controls" "$flips"
