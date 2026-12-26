#!/bin/sh
# Rebuild the prediction table without compiling or importing Parse.
case $0 in */*) . "${0%/*}/unit_common.sh" ;; *) . ./unit_common.sh ;; esac
src=test/blade/check_grammar_table.blade
grammar=grammar/blade.ebnf
parser=src/parse.blade
"$bin/blade_rel" check "$src"
"$bin/blade_rel" fmt "$src" >"$d/fmt"
cmp "$d/fmt" "$src"
for mode in dev release; do
    "$bin/blade_rel" --mode="$mode" src/lex.blade "$src" -o "$d/$mode"
    "$d/$mode" "$grammar" "$parser" >"$d/$mode.stats"
done
expect_output 5 wc -l <"$d/dev.stats"
for field in states tokens columns edges grammar_bytes; do
    expect_output 1 grep -Ec "^$field=[1-9][0-9]*$" "$d/dev.stats"
done
cmp "$d/dev.stats" "$d/release.stats"
while IFS= read -r line; do printf '%s\n' "$line"; done <"$d/release.stats"

controls=0
reject() {
    rc=0
    "$d/release" "$2" "$3" >"$d/rejected" || rc=$?
    if [ "$rc" -ne "$1" ] || [ -s "$d/rejected" ]; then
        echo "expected grammar rejection $1, got $rc" >&2
        exit 1
    fi
    controls=$((controls+1))
}

# Mutate one hex digit in each table without changing the token stream.
for pair in Column:8 Row:9 Edges:10; do
    active=0 changed=0
    while IFS= read -r line; do
        case $line in
            *"(const ${pair%:*}"*) active=1 ;;
            *'"'*)
                if [ "$active" = 1 ]; then
                    value=${line#*\"}
                    case $value in 0*) flip=1 ;; *) flip=0 ;; esac
                    line="${line%%\"*}\"$flip${value#?}"
                    active=0 changed=$((changed+1))
                fi ;;
        esac
        printf '%s\n' "$line"
    done <"$parser" >"$d/altered.blade"
    [ "$changed" = 1 ] || fail "expected one mutation for $pair"
    reject "${pair#*:}" "$grammar" "$d/altered.blade"
done

# Check that the grammar is used semantically: equivalent spellings pass;
# left recursion, ambiguity and a changed continuation are distinct failures.
for change in equivalent recursion conflict shape; do
    while IFS= read -r line; do
        case "$change:$line" in
            'equivalent:proof '*) line="${line%step+*}step step* \")\"" ;;
            'recursion:module '*) line="$line | module" ;;
            'conflict:expr '*) line="$line | name" ;;
            'shape:proof '*) line="${line%step+*}step step+ \")\"" ;;
        esac
        printf '%s\n' "$line"
    done <"$grammar" >"$d/changed.ebnf"
    expect_miss "no $change mutation" cmp -s "$grammar" "$d/changed.ebnf"
    case $change in
        equivalent)
            "$d/release" "$d/changed.ebnf" "$parser" >"$d/again"
            cmp "$d/release.stats" "$d/again" ;;
        recursion) reject 5 "$d/changed.ebnf" "$parser" ;;
        conflict) reject 6 "$d/changed.ebnf" "$parser" ;;
        shape) reject 9 "$d/changed.ebnf" "$parser" ;;
    esac
done
printf 'grammar_controls=%d\n' "$controls"
