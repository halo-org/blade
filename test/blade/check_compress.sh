#!/bin/sh
case $0 in */*) . "${0%/*}/unit_common.sh" ;; *) . ./unit_common.sh ;; esac
lib=src/std/compress.blade
suite=test/blade/std_compress.blade
./check.sh --built "$bin" "$lib" "$suite" >/dev/null
runs=0 audits=0 controls=0
for mode in --mode=dev build --mode=release; do
    rm -f "$d/test"
    cc=$blade
    if [ "$mode" = --mode=dev ]; then cc=$bin/blade1; fi
    "$cc" "$mode" --nonfunc "$lib" "$suite" -o "$d/test"
    # build selects audited Release. The extra raw Release run exercises
    # optimized loop code outside the verifier's instruction set.
    if [ "$mode" != --mode=release ]; then
        verify_both 0 "$d/test"
        audits=$((audits+2))
    fi
    "$d/test"
    runs=$((runs+1))
done

# Reduce one exported budget by one, keeping the executable bodies intact.
for fn in compress-block decompress-block; do
    lower_bound "$fn" steps <"$lib" >"$d/short"
    status 53 "$blade" build --nonfunc "$d/short" "$suite" -o "$d/bad" 2>"$d/log"
    grep -q "^steps budget: $fn$" "$d/log"
    [ ! -e "$d/bad" ]
    lower_bound "$fn" stack <"$lib" >"$d/short"
    status 8 "$blade" build --nonfunc "$d/short" "$suite" -o "$d/bad" 2>"$d/error"
    grep -Fq 'CFG peak requires' "$d/error"
    [ ! -e "$d/bad" ]
    controls=$((controls+2))
done
printf 'compress_runs=%d compress_audits=%d compress_controls=%d\n' "$runs" "$audits" "$controls"
