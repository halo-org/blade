#!/bin/sh
# Supply a bootstrap directory or build one from scratch.
case $0 in */*) . "${0%/*}/check_common.sh" ;; *) . ./check_common.sh ;; esac
private_build "$@"
lib=src/std/sha512.blade
vectors=test/blade/std_sha512.blade
entry=test/blade/ct_verify_sha512.blade
"$cc" core "$lib" "$entry"
"$cc" core "$lib" "$vectors"
"$cc" audit "$lib" >"$d/audit"
grep -Fxq 'trust Sha512' "$d/audit"
check_ct_metadata "$lib"
for src in "$lib" "$vectors" "$entry"; do
    "$cc" fmt "$src" >"$d/fmt"
    cmp "$src" "$d/fmt"
done

# Give SHA-512 one step less than its structural cost. Separately, halve
# the compression function's stack budget without changing any code.
lower_bound sha512 steps <"$lib" >"$d/steps.blade"
active=no changed=0
while IFS= read -r line; do
    case $line in
        '  (fn compress '*) active=yes ;;
        '  (fn '*) active=no ;;
        '    (bounds (stack '*)
            if [ "$active" = yes ]; then
                tail=${line#*'(stack '}
                stack=${tail%%')'*}
                line="    (bounds (stack $((stack / 2)))${tail#*')'}"
                changed=$((changed+1))
            fi ;;
    esac
    printf '%s\n' "$line"
done <"$lib" >"$d/stack.blade"
[ "$changed" -eq 1 ]

# The two SHA-512 outputs agree, but a branch on those bytes is secret.
changed=0
while IFS= read -r line; do
    case $line in
        *'(assert (sha384 msg small))'*)
            changed=$((changed+1))
            line='      (assert (== (at out 0) (at split 0)))' ;;
    esac
    printf '%s\n' "$line"
done <"$entry" >"$d/secret.blade"
[ "$changed" -eq 1 ]

# Enforce publication as well as independent verification of both tiers.
"$cc" build --nonfunc "$lib" "$vectors" -o "$d/gated"
"$d/gated"
"$cc" build --nonfunc "$lib" "$entry" -o "$d/closed"
verify_both 0 "$d/closed"
"$d/closed"
for mode in dev release; do
    rm -f "$d/vectors" "$d/ct" "$d/secret" "$d/stack"
    case $mode in dev) compiler=$bin/blade1 ;; release) compiler=$cc ;; esac
    "$compiler" "--mode=$mode" --nonfunc "$lib" "$vectors" -o "$d/vectors"
    "$d/vectors"
    "$compiler" "--mode=$mode" --nonfunc "$lib" "$entry" -o "$d/ct"
    verify_both 0 "$d/ct"
    "$d/ct"
    printf 'x' >>"$d/ct"
    verify_both 8 "$d/ct"
    if [ "$mode" = release ]; then
        reject_release "$compiler" "$d/secret" --nonfunc "$lib" "$d/secret.blade"
    else
        "$compiler" "--mode=$mode" --nonfunc "$lib" "$d/secret.blade" -o "$d/secret"
        "$d/secret"
        verify_both 8 "$d/secret"
    fi
    if [ "$mode" = release ]; then
        reject_release "$compiler" "$d/stack" --nonfunc "$d/stack.blade" "$entry" 2>"$d/error"
    else
        "$compiler" "--mode=$mode" --nonfunc "$d/stack.blade" "$entry" -o "$d/stack"
        [ -s "$d/stack" ]
        verify_both 8 "$d/stack" 2>"$d/error"
    fi
    grep -Fq 'CFG peak requires' "$d/error"
    status=0
    "$compiler" "--mode=$mode" --nonfunc "$d/steps.blade" "$entry" \
        -o "$d/rejected" 2>"$d/error" || status=$?
    if [ "$status" != 53 ] || [ -e "$d/rejected" ] || ! grep -Fxq 'steps budget: sha512' "$d/error"; then
        cat "$d/error" >&2
        echo "$mode: expected rejection of the reduced SHA-512 step budget" >&2
        exit 1
    fi
done

# Vary message and prefix independently. Crossing the padding threshold
# must change the event stream even when both inputs use the same byte.
"$cc" --mode=trace --nonfunc "$lib" "$vectors" -o "$d/trace"
pairs=0
left= right= n=0
for len in 1 111 112 127 128 129 256; do
    while [ "$n" -lt "$len" ]; do
        left=${left}a right=${right}Z n=$((n + 1))
    done
    "$d/trace" "$left" "$left" 2>"$d/a"
    "$d/trace" "$left" "$right" 2>"$d/b"
    "$d/trace" "$right" "$left" 2>"$d/c"
    bytes=$(wc -c <"$d/a") || exit $?
    [ "$bytes" -gt 0 ] && [ "$((bytes % 16))" -eq 0 ] || exit 1
    cmp "$d/a" "$d/b"
    cmp "$d/a" "$d/c"
    pairs=$((pairs + 2))
    if [ "$len" = 111 ]; then cp "$d/a" "$d/short"; fi
    if [ "$len" = 112 ]; then
        expect_miss 'Missing SHA-512 trace variation across the padding boundary' cmp -s "$d/a" "$d/short"
    fi
done
count=$(grep -Ec '^      [(]call vector( |$)' "$vectors") || exit $?
[ "$count" -eq 16 ]
printf 'sha512_vectors=%d sha512_mutations=%d sha512_splits=257 sha512_invalid_lengths=5 ' \
    "$count" "$((8 * (64 + 48)))"
printf 'sha512_trace_pairs=%d sha512_ct_images=2 sha512_controls=8\n' "$pairs"
