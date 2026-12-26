#!/bin/sh
# Run from the repository root. Only a verified, canonical renderer reaches stdout.
if [ "$#" -ne 4 ]; then
    echo "usage: $0 BUILD HTMLGEN TEMPLATE CALLER" >&2
    exit 9
fi
bin=$1 gen=$2 template=$3 caller=$4
cc=$bin/blade_rel
d=$(mktemp -d) || exit 9
trap 'rm -rf "$d"' 0
trap 'exit 9' HUP INT TERM

# Use operation order, not raw output offsets, after formatting. Keep the
# compiler's own diagnostics, including errors outside generated code.
rejected() {
    echo "$template: HT008 renderer rejected at $1" >&2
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
"$cc" fmt "$d/raw" >"$d/module.blade" || rejected fmt
"$cc" fmt "$d/module.blade" >"$d/repeat" || rejected fmt
cmp "$d/module.blade" "$d/repeat" >&2 || rejected canonicality
lib=src/std/html.blade
"$cc" check "$lib" "$d/module.blade" "$caller" >&2 || rejected check
"$cc" audit "$lib" "$d/module.blade" "$caller" >/dev/null || rejected audit
"$cc" build --nonfunc --invariants "$lib" "$d/module.blade" "$caller" -o "$d/demo" || rejected build
"$bin/blade1" verify "$d/demo" || rejected verify
"$cc" verify "$d/demo" || rejected verify
cat "$d/module.blade"
