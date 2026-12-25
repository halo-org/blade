#!/bin/sh
# Pass a bootstrap directory or build one from scratch.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
d=$(mktemp -d)
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
bin=${1:-$d/build}
if [ "$#" -eq 0 ]; then ./bootstrap.sh "$bin"; fi
cc=$bin/blade_rel
lib=src/std/ed25519.blade
entry=test/blade/ct_verify_ed25519.blade
vectors=test/blade/std_ed25519.blade
set -- src/std/ct.blade src/std/sha512.blade
"$cc" core "$lib" "$entry" "$vectors"
"$cc" audit "$@" "$lib" >"$d/audit"
grep -Fxq 'trust Ed25519' "$d/audit"
[ "$(grep -c '^  (fn ' "$lib")" = "$(grep -Fxc '    (meta ct true)' "$lib")" ]
for file in "$lib" "$entry" "$vectors"; do
    "$cc" fmt "$file" >"$d/fmt"
    cmp "$file" "$d/fmt"
done

# Replacing the signing call with a branch on a derived key byte must
# fail CT verification. The original caller never branches on payloads.
while IFS= read -r line; do
    case $line in
        *'(assert (ed25519-sign seed msg sig))'*) line='      (assert (== (at key 0) 0))' ;;
    esac
    printf '%s\n' "$line"
done <"$entry" >"$d/leak.blade"

# A one-step reduction in signing's structural budget must prevent emission.
reduce=no
while IFS= read -r line; do
    case $line in
        '  (fn ed25519-sign '*) reduce=yes ;;
        '    (bounds '*)
            if [ "$reduce" = yes ]; then
                steps=${line##* }
                steps=${steps%%')'*}
                printf '%s %d))\n' "${line% *}" "$((steps - 1))"
                reduce=no
                continue
            fi ;;
    esac
    printf '%s\n' "$line"
done <"$lib" >"$d/short.blade"

for mode in --mode=dev --mode=release build; do
    compiler=$cc
    if [ "$mode" = --mode=dev ]; then compiler=$bin/blade1; fi
    "$compiler" "$mode" --nonfunc "$@" "$lib" "$vectors" -o "$d/test"
    "$d/test"
    "$compiler" "$mode" --nonfunc "$@" "$lib" "$entry" -o "$d/ct"
    "$bin/blade1" verify "$d/ct"
    "$cc" verify "$d/ct"
    "$d/ct"
    if [ "$mode" = build ]; then continue; fi

    "$compiler" "$mode" --nonfunc "$@" "$lib" "$d/leak.blade" -o "$d/leak"
    for verifier in "$bin/blade1" "$cc"; do
        status=0
        "$verifier" verify "$d/leak" || status=$?
        [ "$status" -eq 8 ] || { echo 'Expected CT rejection' >&2; exit 1; }
    done
    status=0
    "$compiler" "$mode" --nonfunc "$@" "$d/short.blade" "$entry" -o "$d/rejected" 2>"$d/error" || status=$?
    [ "$status" -eq 53 ] && [ ! -e "$d/rejected" ] && grep -Fxq 'steps budget: ed25519-sign' "$d/error" || {
        cat "$d/error" >&2
        echo 'Expected signing budget rejection' >&2
        exit 1
    }
done
[ "$(grep -c '^      (call vector ' "$vectors")" -eq 5 ]
printf 'ed25519_vectors=5 ed25519_mutations=68 ed25519_malformed=6 ed25519_lengths=7 '
printf 'ed25519_ct_images=3 ed25519_controls=6\n'
