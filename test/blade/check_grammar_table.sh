#!/bin/bash
# Regenerate all predictions and compare their canonical sparse encoding.
set -euo pipefail
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
[[ -x build/blade_rel ]] || ./bootstrap.sh build
d=$(mktemp -d build/tables.XXXXXXXX)
trap 'rm -rf "$d"' EXIT
checker=test/blade/check_grammar_table.blade
grammar=grammar/blade.ebnf
parser=src/parse.blade
build/blade_rel fmt "$checker" | cmp - "$checker"
build/blade_rel check "$checker"
build/blade_rel --mode=release src/lex.blade test/blade/support.blade "$checker" -o "$d/check"
"$d/check" "$grammar" "$parser"

controls=0
reject() {
    local want=$1 status=0
    "$d/check" "$2" "$3" >"$d/out" || status=$?
    if [[ $status != "$want" || -s $d/out ]]; then
        printf 'grammar control %d: expected %s, got %s\n' "$controls" "$want" "$status" >&2
        exit 1
    fi
    ((++controls))
}
# Change a valid hex digit independently in each of the three strings.
source=$(<"$parser")
for key in Column Row Edges; do
    tail=${source#*"(const $key"}
    tail=${tail#*\"}
    printf '%sf%s\n' "${source%"$tail"}" "${tail:1}" >"$d/table"
    reject 7 "$grammar" "$d/table"
done
# A non-conflicting change to the grammar must also change the machine.
ebnf=$(<"$grammar")
printf '%s\n' "${ebnf/axiom+/axiom}" >"$d/syntax"
reject 7 "$d/syntax" "$parser"
printf '%s\n' "${ebnf/decl+/decl+ | decl}" >"$d/syntax"
reject 4 "$d/syntax" "$parser"
printf '%s\n' "${ebnf/axiom+/undefined+}" >"$d/syntax"
reject 3 "$d/syntax" "$parser"
printf 'grammar_controls=%d\n' "$controls"
