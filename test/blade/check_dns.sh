#!/bin/sh
. "${0%/*}/unit_common.sh"
lib=src/std/dns.blade
suite=test/blade/std_dns.blade
./check.sh --built "$bin" "$lib" "$suite" >"$d/view"
grep -Fxq 'trust Dns' "$d/view"
"$blade" audit --status "$lib" >"$d/status"
"$bin/blade1" audit --strict "$lib" >"$d/strict"
cmp "$d/status" "$d/strict"
posts=$(grep -Fc 'ensures [proved]' "$d/status")
[ "$posts" -eq 9 ]

# Exercise the raw optimizer separately from the two machine-verified images.
audits=0 controls=0
for mode in --mode=dev build --mode=release; do
    cc=$blade
    if [ "$mode" = --mode=dev ]; then cc=$bin/blade1; fi
    "$cc" "$mode" --nonfunc "$lib" "$suite" -o "$d/test"
    if [ "$mode" != --mode=release ]; then
        "$bin/blade1" verify "$d/test"
        "$blade" verify "$d/test"
        audits=$((audits + 2))
    fi
    "$d/test"
done

# Tighten one length postcondition or resource budget, never the body.
reduce() {
    active=no
    while IFS= read -r line; do
        case $line in
            "  (fn $1 "*) active=yes ;;
            *"($2 "*)
                if [ "$active" = yes ]; then
                    rest=${line#*"($2 "}
                    n=${rest%%")"*}
                    line=${line%"$rest"}$((n - 1))${rest#"$n"}
                    active=no
                fi ;;
        esac
        printf '%s\n' "$line"
    done <"$lib" >"$d/less.blade"
}
for fn in dns-read-header dns-write-header dns-read-name dns-write-name \
    dns-read-question dns-write-question dns-read-record dns-write-record dns-match; do
    reduce "$fn" '<= result'
    status 6 "$blade" audit --strict "$d/less.blade" >"$d/report" 2>"$d/error"
    grep -Fq "Unproved VC: ensures $fn:" "$d/error"
    reduce "$fn" steps
    status 53 "$blade" build --nonfunc "$d/less.blade" "$suite" -o "$d/bad" 2>"$d/error"
    grep -Fxq "steps budget: $fn" "$d/error"
    [ ! -e "$d/bad" ]
    reduce "$fn" stack
    status 8 "$blade" build --nonfunc "$d/less.blade" "$suite" -o "$d/bad"
    [ ! -e "$d/bad" ]
    controls=$((controls + 3))
done

# Count each two-byte name, transaction ID and RDLENGTH once across tiers.
printf 'dns_wire_cases=%d dns_posts=%d dns_audits=%d dns_controls=%d\n' \
    "$((65536 * (1 + 1 + 5)))" "$posts" "$audits" "$controls"
