#!/bin/sh
# Supply a bootstrap directory, or build in an empty temporary directory.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
d=$(mktemp -d)
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
bin=${1:-$d/build}
if [ "$#" = 0 ]; then ./bootstrap.sh "$bin"; fi
cc=$bin/blade_rel
lib=src/std/kdf.blade
entry=test/blade/ct_verify_kdf.blade
vectors=test/blade/std_kdf.blade
set -- src/std/ct.blade src/std/sha256.blade src/std/hmac.blade src/std/sha512.blade
"$cc" core "$lib" "$entry" "$vectors"
"$cc" audit "$@" "$lib" >"$d/audit"
grep -Fxq 'trust Kdf' "$d/audit"
if grep -Eq '(^|[ (])(linux|trust)([ )]|$)' "$lib"; then exit 1; fi
[ "$(grep -c '^  (fn ' "$lib")" -eq 6 ]
[ "$(grep -Fxc '    (meta ct true)' "$lib")" -eq 6 ]
[ "$(grep -Fc '(heap 0)' "$lib")" -eq 6 ]
for file in "$lib" "$entry" "$vectors"; do
    "$cc" fmt "$file" >"$d/fmt"
    cmp "$file" "$d/fmt"
done

# Use the same CT closure to test the two sides of the public/secret
# boundary. Drop the last derivation to leave room in the step budget.
probe() {
    while IFS= read -r line; do
        case $line in
            *'(assert (pbkdf2-hmac-sha256 key salt 2 out))'*)
                line="      (assert (pbkdf2-hmac-sha256 key salt (+ 2 $1) out))" ;;
            *'(assert (hkdf-sha512 salt tag key out))'*) line="      (assert $2)" ;;
        esac
        printf '%s\n' "$line"
    done <"$entry"
}
probe '(len salt)' '(== (len out) 65)' >"$d/public.blade"
probe '(u64 (at salt 0))' '(== (len out) 65)' >"$d/secret-count.blade"
probe '(len salt)' '(== (at out 0) 0)' >"$d/secret-byte.blade"

# One fewer structural step must block publication entirely.
reduce=no
while IFS= read -r line; do
    case $line in
        '  (fn pbkdf2-hmac-sha256') reduce=yes ;;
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

verify() {
    for verifier in "$bin/blade1" "$cc"; do
        status=0
        "$verifier" verify "$2" || status=$?
        if [ "$status" -ne "$1" ]; then
            echo "$verifier verify $2: expected $1, got $status" >&2
            exit 1
        fi
    done
}

# The pure entry is independently certified in both raw tiers, not just
# via build's verified fallback. The vector runner compares secret output
# bytes outside the CT closure. Also require its gated image to verify.
for mode in --mode=dev --mode=release build; do
    compiler=$cc
    if [ "$mode" = --mode=dev ]; then compiler=$bin/blade1; fi
    "$compiler" "$mode" --nonfunc --invariants "$@" "$lib" "$entry" -o "$d/ct"
    verify 0 "$d/ct"
    "$d/ct"
    "$compiler" "$mode" --nonfunc --invariants "$@" "$lib" "$vectors" -o "$d/vectors"
    "$d/vectors"
    # Only the pure entry is CT throughout. Require verification of the
    # Dev runner and the published runner, which may use Dev fallback.
    case $mode in --mode=dev|build) verify 0 "$d/vectors" ;; esac
    if [ "$mode" = build ]; then continue; fi
    for name in public secret-count secret-byte; do
        "$compiler" "$mode" --nonfunc --invariants "$@" "$lib" "$d/$name.blade" -o "$d/$name"
        if [ "$name" = public ]; then verify 0 "$d/public"; "$d/public"
        else verify 8 "$d/$name"; fi
    done
    printf x >>"$d/ct"
    verify 8 "$d/ct"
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
    bytes=$(wc -c <"$d/ref")
    [ "$bytes" -gt 0 ] && [ "$((bytes % 16))" -eq 0 ] || exit 1
    "$d/trace" "$right" "$left" "$left" 2>"$d/key"
    "$d/trace" "$left" "$right" "$left" 2>"$d/salt"
    "$d/trace" "$left" "$left" "$right" 2>"$d/info"
    for other in key salt info; do cmp "$d/ref" "$d/$other"; done
    pairs=$((pairs + 3))
    case $len in
        64|128) cp "$d/ref" "$d/boundary" ;;
        65|129) if cmp -s "$d/ref" "$d/boundary"; then
            echo "Trace missed key boundary at $len" >&2; exit 1
        fi ;;
    esac
done
[ "$(grep -Ec '^      [(]assert [(]== [(]at [a-z]+ [0-9]+[)] 165[)][)]$' "$vectors")" -eq 10 ]
[ "$(grep -c '^      (call mac-vector' "$vectors")" -eq 9 ]
[ "$(grep -c '^      (call hk-vector' "$vectors")" -eq 3 ]
[ "$(grep -Fc '      (assert (not (' "$vectors")" -eq 15 ]
printf 'kdf_pb_vectors=8 kdf_mac_vectors=9 kdf_hk_vectors=3 kdf_max_outputs=2 kdf_invalid=15 '
printf 'kdf_trace_pairs=%d kdf_ct_images=3 kdf_controls=8\n' "$pairs"
