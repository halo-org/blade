#!/bin/sh
# Differential fuzzer: Dev vs Audited Build vs Tuned Release vs Trace parity.
case $0 in */*) . "${0%/*}/unit_common.sh" ;; *) . ./unit_common.sh ;; esac
f=test/blade/diff_fuzz.blade
"$blade" fmt "$f" >"$d/fmt"
cmp "$f" "$d/fmt"
"$blade" build "$f" -o "$d/gen"

batches=0
functions=0
runs=0
verifications=0

for b in 0 1 2 3 4 5 6 7; do
    "$d/gen" "$b" >"$d/raw.blade"
    "$blade" fmt "$d/raw.blade" >"$d/b$b.blade"
    "$blade" fmt "$d/b$b.blade" >"$d/b$b.again"
    cmp "$d/b$b.blade" "$d/b$b.again"
    expect_output 128 grep -c '^  (fn fn[0-9]' "$d/b$b.blade"

    rm -f "$d/dev" "$d/built" "$d/rel" "$d/tr"
    "$bin/blade1" --mode=dev "$d/b$b.blade" -o "$d/dev"
    verify_both 0 "$d/dev"
    verifications=$((verifications + 2))
    "$d/dev" >"$d/dev.out"
    expect_output 17 wc -c <"$d/dev.out"
    runs=$((runs + 1))

    "$blade" build "$d/b$b.blade" -o "$d/built"
    verify_both 0 "$d/built"
    verifications=$((verifications + 2))
    "$d/built" >"$d/built.out"
    cmp "$d/dev.out" "$d/built.out" || fail "batch $b: dev vs build mismatch"
    runs=$((runs + 1))

    "$blade" --mode=release "$d/b$b.blade" -o "$d/rel"
    case $b in
        0|1|2|6)
            "$blade" verify "$d/rel"
            verifications=$((verifications + 1)) ;;
        *)
            expect_miss "batch $b: tuned release did not diverge from dev" cmp -s "$d/dev" "$d/rel" ;;
    esac
    "$d/rel" >"$d/rel.out"
    cmp "$d/dev.out" "$d/rel.out" || fail "batch $b: dev vs release mismatch"
    runs=$((runs + 1))

    "$blade" --mode=trace "$d/b$b.blade" -o "$d/tr"
    "$blade" verify "$d/tr"
    verifications=$((verifications + 1))
    "$d/tr" >"$d/tr.out" 2>/dev/null
    cmp "$d/dev.out" "$d/tr.out" || fail "batch $b: dev vs trace mismatch"
    runs=$((runs + 1))

    batches=$((batches + 1))
    functions=$((functions + 128))
done

printf 'diff_batches=%d diff_functions=%d diff_runs=%d diff_verifications=%d\n' \
    "$batches" "$functions" "$runs" "$verifications"

