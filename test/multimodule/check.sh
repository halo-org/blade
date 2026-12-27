#!/bin/sh
# Exercise the native, multi-file proof gate on both self-hosted compilers.
set -eu
export LC_ALL=C CDPATH=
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
        cat "$tmp/error" >&2
        printf 'Expected rejection (%s), got exit %d: %s\n' "$reason" "$status" "$*" >&2
        exit 1
    fi
    controls=$((controls + 1))
}

reject_cases() {
    reason=$1 fixtures=$2; shift 2
    for fixture in $fixtures; do
        reject "$reason" "$compiler" --mode="$mode" "$cases/$fixture.blade" "$@"
    done
}

expect_42() {
    status=0
    "$tmp/$1" || status=$?
    [ "$status" -eq 42 ]
    checks=$((checks + 1))
}

# Tamper *after* Solver's internal replay, leaving Direct's independent
# verification as the only check between this result and publication.
changed=0
while IFS= read -r line; do
    case $line in
        *'(body (return 4)))')
            line="${line%' (return 4)))'} (when (> (field v kind) 10) (body (put cert 1 0))) (return 4)))"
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

# Confirm a complete miss or hit for each input in order, not just a total.
packet_cached() {
    state=$1; shift
    printf "cache $state: %s\n" "$@" >"$tmp/expected"
    "$compiler" --mode="$mode" --invariants --cache "$@" -o "$tmp/replay" 2>"$tmp/log" || {
        cat "$tmp/log" >&2
        exit 1
    }
    cmp "$tmp/expected" "$tmp/log"
    "$tmp/replay"
    checks=$((checks + 2))
}

packet_order() {
    # Source audit proves the exported contracts and both loop invariants.
    # The private Tally invariant is checked separately by --invariants.
    "$compiler" audit --strict "$@" >"$tmp/audit"
    grep -Fq 'proved_clauses=14 unproved_clauses=1 unproved_export_clauses=0' "$tmp/audit"
    [ "$(grep -Fc 'invariant [proved]' "$tmp/audit")" -eq 2 ]
    "$compiler" --mode="$mode" --invariants "$@" -o "$tmp/plain"
    "$tmp/plain"
    packet_cached hit "$@"
    cmp "$tmp/plain" "$tmp/replay"
    checks=$((checks + 4))
    orders=$((orders + 1))
}

# Edit one module in place beside its valid sidecars, then restore it.
packet_mutation() {
    while IFS= read -r line; do
        case $line in
            *"$2"*) line=${line%%"$2"*}$3${line#*"$2"} ;;
        esac
        printf '%s\n' "$line"
    done <"$cases/packet/$1.blade" >"$packet/$1.blade"
    reject "$4" "$compiler" --mode="$mode" --invariants --cache "$packet"/*.blade
    cp "$cases/packet/$1.blade" "$packet"
}

packet_suite() {
    packet=$tmp/$mode
    mkdir "$packet"
    cp "$cases"/packet/*.blade "$packet"
    set -- "$packet"/*.blade
    packet_cached miss "$@"
    orders=0
    for a do
        for b do
            [ "$a" != "$b" ] || continue
            for c do
                [ "$c" != "$a" ] && [ "$c" != "$b" ] || continue
                for d do
                    [ "$d" != "$a" ] && [ "$d" != "$b" ] && [ "$d" != "$c" ] || continue
                    packet_order "$a" "$b" "$c" "$d"
                done
            done
        done
    done
    [ "$orders" -eq 24 ]
    reject 'certificate replay' "$tmp/tampered" --mode="$mode" --invariants "$@"

    # Weaken true postconditions without changing executable code. Callers
    # must lose, respectively, the index, trip count and accumulator proofs.
    packet_mutation layout '(< result n)' '(<= result n)' 'ensures trailer-position:'
    packet_mutation layout '(== result 4)' '(<= result 4)' 'loop bound header-sum:'
    packet_mutation bytes '(<= result 255)' '(<= result 256)' 'invariant step header-sum:'
    packet_mutation bytes '(at bytes index)' '(at bytes (len bytes))' 'slice index octet:'
    packet_mutation packet 'batch.accepted accepted' 'batch.accepted 5' 'struct invariant main:'

    neg=$cases/packet-controls
    set -- "$compiler" --mode="$mode" --invariants
    reject ensures "$@" "$neg"/cycle-*.blade
    set -- "$@" "$packet/layout.blade" "$packet/bytes.blade"
    # Neither caller-local n nor the first branch of an OR binds a result.
    reject 'requires main:' "$@" "$neg/shadow.blade"
    reject 'requires main:' "$@" "$neg/disjunction.blade"
    reject 'requires tail:' "$@" "$neg/reassign.blade"
    reject 'ensures size:' "$@" "$neg/partial.blade"
    # -1 < 2 as i64 is not an unsigned upper bound. The current unsigned
    # fragment rejects the signed postcondition at the definition itself.
    reject 'ensures offset:' "$@" "$neg/signed.blade"
}

for file in "$cases"/packet/*.blade "$cases"/packet-controls/*.blade; do
    "$boot/blade_rel" fmt "$file" >"$tmp/fmt"
    cmp "$file" "$tmp/fmt"
done

# A runtime assertion still executes its calls. The caller guarantees
# k <= 40, so only the first offset satisfies successor's strict bound.
assertion_case() {
    cat >"$tmp/assert-call.blade" <<EOF
(module Calls (export main) (import Checked)
  (fn probe (params (k u64)) u64 (bounds (stack 256) (steps 8192))
    (spec (requires (< k 41)) (ensures (== result 42)))
    (body (assert (<= (successor (+ k $1)) 42)) (return 42)))
  (fn main (params) u64 (bounds (stack 512) (steps 32768))
    (spec (ensures (== result 42))) (body (return (probe 40)))))
EOF
}

# Keep sidecars out of the fixture directory. List the facade first, then
# replay with both libraries before it in the input order.
cp "$cases/facade.blade" "$cases/bounds.blade" "$cases/checked.blade" "$tmp"
for mode in dev release; do
    case $mode in dev) compiler=$boot/blade1 ;; release) compiler=$boot/blade_rel ;; esac
    packet_suite
    lib=$cases/checked.blade
    set -- "$tmp/assert-call.blade" "$lib"
    assertion_case 1
    "$compiler" audit --status "$@" >"$tmp/audit"
    grep -Fq 'requires [proved] (and (> x 0) (< x 42))' "$tmp/audit"
    checks=$((checks + 1))
    "$compiler" build --nonfunc "$@" -o "$tmp/asserted"
    expect_42 asserted
    assertion_case 2
    reject 'requires probe:' "$compiler" build --nonfunc "$@"
    reject 'requires probe:' "$compiler" --mode="$mode" "$@"
    "$compiler" --mode="$mode" "$lib" "$cases/good.blade" -o "$tmp/good"
    expect_42 good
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
    expect_42 cold
    expect_42 warm

    set -- "$lib" "$cases/bounds.blade"
    reject_cases ensures 'bad-return fallthrough circular-post' "$@"
    reject_cases requires 'opaque-post vacuous-post different-slice' "$@"
    reject_cases 'slice index' 'loose-index shifted-index' "$@"
    reject_cases arithmetic distinct-results "$@"
    reject_cases requires 'requires unknown preindex' "$lib"
    reject_cases ensures ensures "$lib"
    reject_cases 'slice index' 'index write' "$lib"
    reject_cases arithmetic 'divisor overflow shift range' "$lib"
    reject_cases 'invariant entry' init "$lib"
    reject_cases 'invariant step' step "$lib"
    reject_cases decreases rank "$lib"
    for expr in '(/ (argc) 0)' '(>> (argc) 64)'; do
        printf '%s\n' "(module Demo (export main) (import)
          (fn main (params) u64 (uses linux) (bounds (stack 64) (heap 0) (steps 64))
            (body (return $expr))))" >"$tmp/static.blade"
        reject arithmetic "$compiler" --mode="$mode" "$tmp/static.blade"
    done
    reject 'certificate replay' "$tmp/tampered" --mode="$mode" "$lib" "$cases/good.blade"
done
printf 'checks=%d controls=%d cert_flips=%d\n' "$checks" "$controls" "$flips"
