#!/bin/sh
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
bin=${1:-build}
if [ ! -x "$bin/blade_rel" ]; then ./bootstrap.sh "$bin"; fi
d=$(mktemp -d "$bin/token.XXXXXXXX")
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
lib=src/std/token.blade
entry=test/blade/ct_verify_token.blade
vectors=test/blade/std_token.blade
set -- src/std/ct.blade src/std/sha512.blade src/std/ed25519.blade src/std/encoding.blade
./check.sh --built "$bin" "$@" "$lib" "$entry" "$vectors" >"$d/audit"
grep -Fxq 'trust Capability' "$d/audit"
for file in "$@" "$lib" "$entry"; do
    [ "$(grep -c '^  (fn ' "$file")" = "$(grep -Fxc '    (meta ct true)' "$file")" ]
done

# A data-dependent branch on the derived key must not pass either verifier.
while IFS= read -r line; do
    case $line in
        *'(ct_eq_bytes "read" '*) line='      (assert (== (at key 0) 0))' ;;
    esac
    printf '%s\n' "$line"
done <"$entry" >"$d/leak.blade"

# Subtract one structural step from each public function in isolation.
for fn in token-issue token-verify; do
    reduce=no
    while IFS= read -r line; do
        case $line in
            "  (fn $fn") reduce=yes ;;
            '    (bounds '*)
                if [ "$reduce" = yes ]; then
                    steps=${line##* }
                    steps=${steps%%')'*}
                    printf '%s %d))\n' "${line% *}" "$((steps-1))"
                    reduce=no
                    continue
                fi ;;
        esac
        printf '%s\n' "$line"
    done <"$lib" >"$d/$fn.blade"
done

images=0 controls=0
for mode in --mode=dev --mode=release build; do
    cc=$bin/blade_rel
    if [ "$mode" = --mode=dev ]; then cc=$bin/blade1; fi
    "$cc" "$mode" --nonfunc "$@" "$lib" "$entry" -o "$d/ct"
    "$bin/blade1" verify "$d/ct"
    "$bin/blade_rel" verify "$d/ct"
    "$d/ct"
    images=$((images+1))
    # Only the test driver branches on decoded values. Its tuned non-CT
    # code can use instructions outside the machine verifier's subset.
    "$cc" "$mode" --nonfunc "$@" "$lib" "$vectors" -o "$d/test"
    if [ "$mode" != --mode=release ]; then "$cc" verify "$d/test"; fi
    "$d/test"
    for fn in token-issue token-verify; do
        status=0
        "$cc" "$mode" --nonfunc "$@" "$d/$fn.blade" "$entry" -o "$d/bad" 2>"$d/error" || status=$?
        [ "$status" -eq 53 ] && [ ! -e "$d/bad" ] && grep -Fxq "steps budget: $fn" "$d/error" || {
            cat "$d/error" >&2; exit 1
        }
        controls=$((controls+1))
    done
    if [ "$mode" = build ]; then continue; fi
    "$cc" "$mode" --nonfunc "$@" "$lib" "$d/leak.blade" -o "$d/leak"
    for verifier in "$bin/blade1" "$bin/blade_rel"; do
        status=0
        "$verifier" verify "$d/leak" || status=$?
        [ "$status" -eq 8 ] || { echo 'expected CT rejection' >&2; exit 1; }
        controls=$((controls+1))
    done
done
[ "$(grep -Fc '      (call tamper key target ' "$vectors")" -eq 11 ]
[ "$(grep -Fc '      (call signed-invalid key target ' "$vectors")" -eq 4 ]
printf 'token_vectors=1 token_tampers=11 token_signed_rejections=4 token_ct_images=%d token_controls=%d\n' \
    "$images" "$controls"
