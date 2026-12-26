#!/bin/sh
# Pass a bootstrap directory or build one from scratch.
case $0 in */*) . "${0%/*}/check_common.sh" ;; *) . ./check_common.sh ;; esac
private_build "$@"
lib=src/std/ed25519.blade
entry=test/blade/ct_verify_ed25519.blade
vectors=test/blade/std_ed25519.blade
set -- src/std/ct.blade src/std/sha512.blade
"$cc" core "$@" "$lib" "$entry"
"$cc" core "$@" "$lib" "$vectors"
"$cc" audit "$@" "$lib" >"$d/audit"
grep -Fxq 'trust Ed25519' "$d/audit"
check_ct_metadata "$lib"
for file in "$lib" "$entry" "$vectors"; do
    "$cc" fmt "$file" >"$d/fmt"
    cmp "$file" "$d/fmt"
done

# Replacing the signing call with a branch on a derived key byte must
# fail CT verification. The original caller never branches on payloads.
changed=0
while IFS= read -r line; do
    case $line in
        *'(assert (ed25519-sign seed msg sig))'*)
            changed=$((changed+1))
            line='      (assert (== (at key 0) 0))' ;;
    esac
    printf '%s\n' "$line"
done <"$entry" >"$d/leak.blade"
[ "$changed" -eq 1 ]

# A one-step reduction in signing's structural budget must prevent emission.
lower_bound ed25519-sign steps <"$lib" >"$d/short.blade"

for mode in --mode=dev --mode=release build; do
    rm -f "$d/test" "$d/ct" "$d/leak"
    compiler=$cc
    if [ "$mode" = --mode=dev ]; then compiler=$bin/blade1; fi
    "$compiler" "$mode" --nonfunc "$@" "$lib" "$vectors" -o "$d/test"
    "$d/test"
    "$compiler" "$mode" --nonfunc "$@" "$lib" "$entry" -o "$d/ct"
    verify_both 0 "$d/ct"
    "$d/ct"
    if [ "$mode" = build ]; then continue; fi

    if [ "$mode" = --mode=release ]; then
        reject_release "$compiler" "$d/leak" --nonfunc "$@" "$lib" "$d/leak.blade"
    else
        "$compiler" "$mode" --nonfunc "$@" "$lib" "$d/leak.blade" -o "$d/leak"
        [ -s "$d/leak" ]
        verify_both 8 "$d/leak"
    fi
    status=0
    "$compiler" "$mode" --nonfunc "$@" "$d/short.blade" "$entry" -o "$d/rejected" 2>"$d/error" || status=$?
    [ "$status" -eq 53 ] && [ ! -e "$d/rejected" ] && grep -Fxq 'steps budget: ed25519-sign' "$d/error" || {
        cat "$d/error" >&2
        echo 'Expected signing budget rejection' >&2
        exit 1
    }
done
expect_output 5 grep -c '^      (call vector ' "$vectors"
printf 'ed25519_vectors=5 ed25519_mutations=68 ed25519_malformed=6 ed25519_lengths=7 '
printf 'ed25519_ct_images=3 ed25519_controls=6\n'
