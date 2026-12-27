#!/bin/sh
# Run after ./bootstrap.sh build. Optional arguments: bootstrap dir, std dir.
# Use complete, unmodified library modules, including their stack contracts.
set -eu
case $0 in */*) . "${0%/*}/check_common.sh" ;; *) . ./check_common.sh ;; esac
check_root
bin=${1:-build}
std=${2:-src/std}
if [ ! -x "$bin/blade_rel" ]; then ./bootstrap.sh "$bin"; fi
check_workspace "$bin/ct-verify.XXXXXXXX"
entry=test/blade/ct_verify_entry.blade
verified=0
rejected=0
check() {
    verify_both "$1" "$d/image" || { echo "$mode/$case: verify failed" >&2; exit 1; }
    if [ "$1" = 0 ]; then
        verified=$((verified+1))
    else
        rejected=$((rejected+1))
    fi
}
compile() {
    fresh_build "$d/image" "$bin/blade_rel" "--mode=$mode" "$@" "$entry"
}
# Paired, source-level controls exercise the same ABI boundaries with one
# changed fact. An uncalled root has no public scalar parameters. Every
# caller must be CT, every call must agree, and every return must be public
# before an instruction can use the result to control a branch or address.
control() {
    case=$1
    printf '(module Control (export) (import) %s)\n' "$3" >"$d/control.blade"
    compile "$d/control.blade"
    check "$2"
}
ct='(meta ct true)'
bounds='(bounds (stack 2048) (steps 1048576))'
caller='(bounds (stack 4096) (steps 4294967296))'
lookup="(fn lookup (params (x (slice u8)) (i u64)) u64 $ct $bounds
         (body (return (at x i))))"
public="(fn fixed (params (x (slice u8))) u64 $ct $caller
         (body (return (lookup x 0))))"
length="(fn size (params (x (slice u8))) u64 $ct $bounds (body (return (len x))))"
witness="(fn read-one (params (x (slice u8))) u64 $ct $caller
          (body (when (== (size x) 0) (body (return 0))) (return (at x 0))))"
summary_controls() {
    control scalar-root 8 "$lookup"
    control all-public 0 "$lookup $public"
    control mixed-actuals 8 "$lookup $public
        (fn mixed (params (x (slice u8))) u64 $ct $caller
          (body (return (lookup x (at x 0)))))"
    control mixed-callers 8 "$lookup $public
        (fn unchecked (params (x (slice u8))) u64 $caller
          (body (return (lookup x 1))))"
    control return-secret 8 "
        (fn value (params (x (slice u8))) u64 $ct $bounds
          (body (when (== (len x) 0) (body (return 0))) (return (at x 0))))
        (fn choose (params (x (slice u8))) u64 $ct $caller
          (body (when (> (value x) 1) (body (return 0))) (return 1)))"
    control forwarded-length 0 "$length $witness"
    control missing-unpack 8 "$length $witness
        (fn unchecked-size (params (x (slice u8))) u64 $ct $caller
          (body (return (size x))))"
    control scaled-secret 8 "
        (fn scaled (params (k u64)) u64 $ct $bounds
          (body (when (< (* k 5) 40) (body (return 1))) (return 0)))"
    control displaced-secret 8 "
        (fn shifted (params (x (slice u8)) (k u64)) u64 $ct $bounds
          (body (return (at x (+ k 8)))))"
    control store-immediate 8 "
        (fn store (params (x (mut-slice u32)) (k u64)) unit $ct $bounds
          (body (put x k 0x61707865) (return unit)))"
}
for f in test/blade/ct_verify_*.blade; do
    "$bin/blade_rel" fmt "$f" >"$d/canonical"
    cmp "$f" "$d/canonical"
done
for mode in dev release; do
    case=public
    compile test/blade/ct_verify_public.blade
    check 0
    case=corrupted
    printf 'x' >>"$d/image"
    check 8
    for case in field array branch select lookup store loop length divisor dividend shift join backedge stack; do
        compile "test/blade/ct_verify_$case.blade"
        check 8
    done
    for module in core/ct crypto/sha256; do
        case=${module##*/}
        compile --nonfunc "$std/$module.blade"
        check 0
    done
    case=hmac
    compile --nonfunc "$std/crypto/hmac.blade" "$std/core/ct.blade" "$std/crypto/sha256.blade"
    check 0
    case=hkdf
    set -- "$std/core/ct.blade" "$std/crypto/sha256.blade" "$std/crypto/hmac.blade" "$std/crypto/hkdf.blade"
    hkdf_entry=test/blade/ct_verify_hkdf.blade
    fresh_build "$d/image" "$bin/blade_rel" "--mode=$mode" --nonfunc "$@" "$hkdf_entry"
    check 0
    "$d/image"
    # The outputs agree, but branching on even one derived byte is forbidden.
    case=hkdf-secret
    matches=0
    while IFS= read -r line; do
        case $line in
            *'(return 0)'*) matches=$((matches+1)); printf '%s\n' '      (assert (== (at split 0) (at together 0)))' ;;
        esac
        printf '%s\n' "$line"
    done <"$hkdf_entry" >"$d/secret.blade"
    [ "$matches" = 1 ]
    fresh_build "$d/image" "$bin/blade_rel" "--mode=$mode" --nonfunc "$@" "$d/secret.blade"
    check 8
    "$d/image"
    # The erased counter on an uncalled chacha20-xor cannot be certified.
    case=unconstrained-counter
    compile "$std/crypto/chacha20.blade"
    check 8
    case=chacha20
    fresh_build "$d/image" "$bin/blade_rel" "--mode=$mode" --nonfunc "$std/crypto/chacha20.blade" \
        test/blade/ct_verify_chacha20.blade
    check 0
    summary_controls
done

# Verify the linked image with both verifiers. A rejected Release build
# must fail in the audit (8), not earlier, and publish no executable.
crypto_image() {
    want=$1
    shift
    for mode in dev release; do
        case $mode in dev) cc=$bin/blade1 ;; release) cc=$bin/blade_rel ;; esac
        fresh_build "$d/image" "$cc" --mode="$mode" --nonfunc "$@"
        check "$want"
        if [ "$want" = 0 ]; then "$d/image"; fi
    done
    mode=build
    clear_output "$d/image"
    rc=0
    "$bin/blade_rel" build --nonfunc "$@" -o "$d/image" || rc=$?
    if [ "$rc" != "$want" ]; then
        printf '%s: expected build exit %d, got %d\n' "$case" "$want" "$rc" >&2
        exit 1
    fi
    if [ "$want" = 0 ]; then
        check 0
        "$d/image"
    else
        no_output "$d/image" || { echo "$case: published rejected image" >&2; exit 1; }
        refused=$((refused+1))
    fi
}

set -- "$std/core/ct.blade" "$std/crypto/sha256.blade" "$std/crypto/hmac.blade" "$std/crypto/hkdf.blade" \
    "$std/crypto/blake2s.blade" "$std/crypto/sha512.blade" "$std/crypto/chacha20.blade" \
    "$std/crypto/x25519.blade" "$std/crypto/ed25519.blade" "$std/crypto/aead_stream.blade"
driver=test/blade/ct_verify_crypto.blade
for source in "$@" "$driver"; do
    check_ct_metadata "$source"
done
case=crypto
refused=0
crypto_image 0 "$@" "$driver"

# Change one public argument at a time. A branch or table index derived
# from any module's output must fail with the libraries left untouched.
for source in "$@"; do
    case $source in
        */ct.blade)          arg='(u8 equal)' ;;
        */sha256.blade)      arg='(at hash 0)' ;;
        */hmac.blade)        arg='(at tag 0)' ;;
        */hkdf.blade)        arg='(at derived 0)' ;;
        */blake2s.blade)     arg='(at blake 0)' ;;
        */sha512.blade)      arg='(at wide 0)' ;;
        */chacha20.blade)    arg='(at cipher 0)' ;;
        */x25519.blade)      arg='(at point 0)' ;;
        */ed25519.blade)     arg='(at signature 0)' ;;
        */aead_stream.blade) arg='(at frame 8)' ;;
        *) echo "missing secret control for $source" >&2; exit 1 ;;
    esac
    for op in branch lookup; do
        case=$source/$op
        matches=0
        while IFS= read -r line; do
            if [ "$line" = "      (call $op 0)" ]; then
                line="      (call $op $arg)"
                matches=$((matches+1))
            fi
            printf '%s\n' "$line"
        done <"$driver" >"$d/control.blade"
        [ "$matches" = 1 ] || { echo "$case: expected one control site" >&2; exit 1; }
        crypto_image 8 "$@" "$d/control.blade"
    done
done
printf 'ct_verified_images=%d ct_rejected_images=%d crypto_modules=%d ct_rejected_builds=%d\n' \
    "$verified" "$rejected" "$#" "$refused"
