#!/bin/sh
case $0 in */*) . "${0%/*}/unit_common.sh" ;; *) . ./unit_common.sh ;; esac
lib=src/std/token.blade
entry=test/blade/ct_verify_token.blade
vectors=test/blade/std_token.blade
set -- src/std/ct.blade src/std/sha512.blade src/std/ed25519.blade src/std/encoding.blade
./check.sh --built "$bin" "$@" "$lib" "$entry" >"$d/ct-audit"
./check.sh --built "$bin" "$@" "$lib" "$vectors" >"$d/audit"
for audit in "$d/ct-audit" "$d/audit"; do
    grep -Fxq 'trust Capability' "$audit"
done
for file in "$@" "$lib" "$entry"; do
    check_ct_metadata "$file"
done

# A data-dependent branch on the derived key must not pass either verifier.
changed=0
while IFS= read -r line; do
    case $line in
        *'(ct_eq_bytes "read" '*)
            changed=$((changed+1))
            line='      (assert (== (at key 0) 0))' ;;
    esac
    printf '%s\n' "$line"
done <"$entry" >"$d/leak.blade"
[ "$changed" -eq 1 ]

# Subtract one structural step from each public function in isolation.
for fn in token-issue token-verify; do
    lower_bound "$fn" steps <"$lib" >"$d/$fn.blade"
done

images=0 controls=0
for mode in --mode=dev --mode=release build; do
    rm -f "$d/test" "$d/ct" "$d/leak"
    cc=$bin/blade_rel
    if [ "$mode" = --mode=dev ]; then cc=$bin/blade1; fi
    "$cc" "$mode" --nonfunc "$@" "$lib" "$entry" -o "$d/ct"
    verify_both 0 "$d/ct"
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
    if [ "$mode" = --mode=release ]; then
        reject_release "$cc" "$d/leak" --nonfunc "$@" "$lib" "$d/leak.blade"
    else
        "$cc" "$mode" --nonfunc "$@" "$lib" "$d/leak.blade" -o "$d/leak"
        [ -s "$d/leak" ]
        verify_both 8 "$d/leak"
    fi
    controls=$((controls+2))
done
expect_output 11 grep -Fc '      (call tamper key target ' "$vectors"
expect_output 4 grep -Fc '      (call signed-invalid key target ' "$vectors"
printf 'token_vectors=1 token_tampers=11 token_signed_rejections=4 token_ct_images=%d token_controls=%d\n' \
    "$images" "$controls"
