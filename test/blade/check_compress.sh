#!/bin/sh
. "${0%/*}/unit_common.sh"
lib=src/std/compress.blade
suite=test/blade/std_compress.blade
./check.sh --built "$bin" "$lib" "$suite" >/dev/null
runs=0 audits=0 controls=0
for mode in --mode=dev build --mode=release; do
    cc=$blade
    if [ "$mode" = --mode=dev ]; then cc=$bin/blade1; fi
    "$cc" "$mode" --nonfunc "$lib" "$suite" -o "$d/test"
    # build selects audited Release. The extra raw Release run exercises
    # optimized loop code outside the verifier's instruction set.
    if [ "$mode" != --mode=release ]; then
        "$bin/blade1" verify "$d/test"
        "$bin/blade_rel" verify "$d/test"
        audits=$((audits+2))
    fi
    "$d/test"
    runs=$((runs+1))
done

# Reduce one exported budget by one, keeping the executable bodies intact.
reduce() {
    active=no
    while IFS= read -r line; do
        case $line in
            "  (fn $1 "*) active=yes ;;
            "    (bounds "*)
                if [ "$active" = yes ]; then
                    tail=${line#*"($2 "}
                    value=${tail%%")"*}
                    line=${line%"$tail"}$((value - 1))${tail#"$value"}
                    active=no
                fi ;;
        esac
        printf '%s\n' "$line"
    done <"$lib"
}
for fn in compress-block decompress-block; do
    reduce "$fn" steps >"$d/short"
    status 53 "$blade" build --nonfunc "$d/short" "$suite" -o "$d/bad" 2>"$d/log"
    grep -q "^steps budget: $fn$" "$d/log"
    [ ! -e "$d/bad" ]
    reduce "$fn" stack >"$d/short"
    status 8 "$blade" build --nonfunc "$d/short" "$suite" -o "$d/bad"
    [ ! -e "$d/bad" ]
    controls=$((controls+2))
done
printf 'compress_runs=%d compress_audits=%d compress_controls=%d\n' "$runs" "$audits" "$controls"
