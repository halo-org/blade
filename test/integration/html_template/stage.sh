#!/bin/sh
# Run from the repository root. Only a verified, canonical renderer reaches stdout.
set -efu
export LC_ALL=C CDPATH=
case $0 in */*) base=${0%/*} ;; *) base=. ;; esac
root=$base/../../..
. "$root/test/blade/check_common.sh"
if [ "$#" -ne 4 ]; then
    echo "usage: $0 BUILD HTMLGEN TEMPLATE CALLER" >&2
    exit 9
fi
bin=$1 gen=$2 template=$3 caller=$4
cc=$bin/blade_rel
check_workspace

# Use operation order, not raw output offsets, after formatting. Keep the
# compiler's own diagnostics, including errors outside generated code.
rejected() {
    printf '%s: HT008 renderer rejected at %s\n' "$template" "$1" >&2
    if [ -s "$d/module.blade" ]; then
        line=0
        while read -r s; do
            line=$((line+1))
            case $s in
                '(set! r (html-'*|'(html-text '*|'(html-open '*|'(html-close '*)
                    read -r op first last <&3 || break
                    echo "  line $line: operation $op from bytes [$first,$last)" >&2 ;;
            esac
        done <"$d/module.blade" 3<"$d/spans"
    fi
    exit 8
}

"$gen" "$template" >"$d/raw" || exit $?
"$gen" "$template" --map >"$d/spans" || exit $?
# The generator writes one unformatted set! per mapped operation.
ops=$(grep -c '^[(]set! r [(]html-' "$d/raw") || rejected generation
bytes=$(wc -c <"$template") || exit 9
rows=0 end=0
while read -r op first last || [ -n "$op$first$last" ]; do
    [ "$op" = "$rows" ] && [ "$first" -ge "$end" ] &&
        [ "$last" -gt "$first" ] && [ "$last" -le "$bytes" ] || rejected map
    rows=$((rows+1)) end=$last
done <"$d/spans"
[ "$rows" = "$ops" ] || rejected map
"$cc" fmt "$d/raw" >"$d/module.blade" || rejected fmt
[ -s "$d/module.blade" ] || rejected fmt
"$cc" fmt "$d/module.blade" >"$d/repeat" || rejected fmt
cmp "$d/module.blade" "$d/repeat" >&2 || rejected canonicality
lib=$root/src/std/encoding/html.blade
"$cc" check "$lib" "$d/module.blade" "$caller" >&2 || rejected check
"$cc" audit "$lib" "$d/module.blade" "$caller" >"$d/audit" || rejected audit
grep '^pure Tpl_' "$d/audit" >/dev/null || rejected audit
(fresh_build "$d/demo" "$cc" build --nonfunc --invariants \
    "$lib" "$d/module.blade" "$caller") >&2 || rejected build
verify_both 0 "$d/demo" >&2 || rejected verify
cat "$d/module.blade"
