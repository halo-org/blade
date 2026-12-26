#!/bin/sh
# Supply a bootstrap directory, or build in an empty temporary directory.
case $0 in */*) . "${0%/*}/check_common.sh" ;; *) . ./check_common.sh ;; esac
private_build "$@"
lib=src/std/kdf.blade
entry=test/blade/ct_verify_kdf.blade
vectors=test/blade/std_kdf.blade
set -- src/std/ct.blade src/std/sha256.blade src/std/hmac.blade src/std/sha512.blade
"$cc" core "$@" "$lib" "$entry"
"$cc" core "$@" "$lib" "$vectors"
"$cc" audit "$@" "$lib" >"$d/audit"
grep -Fxq 'trust Kdf' "$d/audit"
expect_miss 'unexpected capability in Kdf' grep -Eq '(^|[ (])(linux|trust)([ )]|$)' "$lib"
expect_output 6 grep -c '^  (fn ' "$lib"
expect_output 6 grep -Fxc '    (meta ct true)' "$lib"
expect_output 6 grep -Fc '(heap 0)' "$lib"
for file in "$lib" "$entry" "$vectors"; do
    "$cc" fmt "$file" >"$d/fmt"
    cmp "$file" "$d/fmt"
done

# Use the same CT closure to test the two sides of the public/secret
# boundary. Drop the last derivation to leave room in the step budget.
probe() {
    count=0 output=0
    while IFS= read -r line; do
        case $line in
            *'(assert (pbkdf2-hmac-sha256 key salt 2 out))'*)
                count=$((count+1))
                line="      (assert (pbkdf2-hmac-sha256 key salt (+ 2 $1) out))" ;;
            *'(assert (hkdf-sha512 salt tag key out))'*)
                output=$((output+1))
                line="      (assert $2)" ;;
        esac
        printf '%s\n' "$line"
    done <"$entry"
    [ "$count:$output" = 1:1 ]
}
probe '(len salt)' '(== (len out) 65)' >"$d/public.blade"
probe '(u64 (at salt 0))' '(== (len out) 65)' >"$d/secret-count.blade"
probe '(len salt)' '(== (at out 0) 0)' >"$d/secret-byte.blade"

# One fewer structural step must block publication entirely.
lower_bound pbkdf2-hmac-sha256 steps <"$lib" >"$d/short.blade"

# The pure entry is independently certified in both raw tiers, not just
# via build's verified fallback. The vector runner compares secret output
# bytes outside the CT closure. Also require its gated image to verify.
for mode in --mode=dev --mode=release build; do
    rm -f "$d/ct" "$d/vectors" "$d/public" "$d/secret-count" "$d/secret-byte"
    compiler=$cc
    if [ "$mode" = --mode=dev ]; then compiler=$bin/blade1; fi
    "$compiler" "$mode" --nonfunc --invariants "$@" "$lib" "$entry" -o "$d/ct"
    verify_both 0 "$d/ct"
    "$d/ct"
    "$compiler" "$mode" --nonfunc --invariants "$@" "$lib" "$vectors" -o "$d/vectors"
    "$d/vectors"
    # Only the pure entry is CT throughout. Require verification of the
    # Dev runner and the published runner, which may use Dev fallback.
    case $mode in --mode=dev|build) verify_both 0 "$d/vectors" ;; esac
    if [ "$mode" = build ]; then continue; fi
    for name in public secret-count secret-byte; do
        if [ "$mode" = --mode=release ] && [ "$name" != public ]; then
            reject_release "$compiler" "$d/$name" --nonfunc --invariants "$@" "$lib" "$d/$name.blade"
            continue
        fi
        "$compiler" "$mode" --nonfunc --invariants "$@" "$lib" "$d/$name.blade" -o "$d/$name"
        [ -s "$d/$name" ]
        if [ "$name" = public ]; then verify_both 0 "$d/public"; "$d/public"
        else verify_both 8 "$d/$name"; fi
    done
    printf x >>"$d/ct"
    verify_both 8 "$d/ct"
    status=0
    "$compiler" "$mode" --nonfunc "$@" "$d/short.blade" "$entry" -o "$d/rejected" 2>"$d/error" || status=$?
    [ "$status" -eq 53 ] && [ ! -e "$d/rejected" ] && grep -Fxq 'steps budget: pbkdf2-hmac-sha256' "$d/error" || {
        cat "$d/error" >&2
        echo 'Expected PBKDF2 step rejection' >&2
        exit 1
    }
done

# Vary each payload independently across both HMAC key block sizes.
"$cc" --mode=trace --nonfunc --invariants "$@" "$lib" "$vectors" -o "$d/trace"
left= right= n=0 pairs=0
for len in 1 64 65 128 129; do
    while [ "$n" -lt "$len" ]; do
        left=${left}a right=${right}Z n=$((n + 1))
    done
    "$d/trace" "$left" "$left" "$left" 2>"$d/ref"
    bytes=$(wc -c <"$d/ref") || exit $?
    [ "$bytes" -gt 0 ] && [ "$((bytes % 16))" -eq 0 ] || exit 1
    "$d/trace" "$right" "$left" "$left" 2>"$d/key"
    "$d/trace" "$left" "$right" "$left" 2>"$d/salt"
    "$d/trace" "$left" "$left" "$right" 2>"$d/info"
    for other in key salt info; do cmp "$d/ref" "$d/$other"; done
    pairs=$((pairs + 3))
    case $len in
        64|128) cp "$d/ref" "$d/boundary" ;;
        65|129) expect_miss "Trace missed key boundary at $len" cmp -s "$d/ref" "$d/boundary" ;;
    esac
done
expect_output 10 grep -Ec '^      [(]assert [(]== [(]at [a-z]+ [0-9]+[)] 165[)][)]$' "$vectors"
expect_output 9 grep -c '^      (call mac-vector' "$vectors"
expect_output 3 grep -c '^      (call hk-vector' "$vectors"
expect_output 15 grep -Fc '      (assert (not (' "$vectors"
printf 'kdf_pb_vectors=8 kdf_mac_vectors=9 kdf_hk_vectors=3 kdf_max_outputs=2 kdf_invalid=15 '
printf 'kdf_trace_pairs=%d kdf_ct_images=3 kdf_controls=8\n' "$pairs"
