#!/bin/sh
# Run after ./bootstrap.sh build. Optional arguments: bootstrap dir, std dir.
# Use complete, unmodified library modules, including their stack contracts.
set -eu
export LC_ALL=C
case $0 in */*) cd "${0%/*}/../.." ;; esac
bin=${1:-build}
std=${2:-src/std}
if [ ! -x "$bin/blade_rel" ]; then ./bootstrap.sh "$bin"; fi
tmp=$(mktemp -d "$bin/ct-verify.XXXXXXXX")
trap 'rm -rf "$tmp"' EXIT
entry=test/blade/ct_verify_entry.blade
verified=0
rejected=0
check() {
    expected=$1
    for verifier in "$bin/blade1" "$bin/blade_rel"; do
        status=0
        "$verifier" verify "$tmp/image" || status=$?
        if [ "$status" != "$expected" ]; then
            printf '%s/%s: %s verify expected %d, got %d\n' \
                "$mode" "$case" "$verifier" "$expected" "$status" >&2
            exit 1
        fi
    done
    if [ "$expected" = 0 ]; then
        verified=$((verified+1))
    else
        rejected=$((rejected+1))
    fi
}
compile() {
    "$bin/blade_rel" "--mode=$mode" "$@" "$entry" -o "$tmp/image"
}
# Paired, source-level controls exercise the same ABI boundaries with one
# changed fact. An uncalled root has no public scalar parameters. Every
# caller must be CT, every call must agree, and every return must be public
# before an instruction can use the result to control a branch or address.
control() {
    case=$1
    printf '(module Control (export) (import) %s)\n' "$3" >"$tmp/control.blade"
    compile "$tmp/control.blade"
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
    "$bin/blade_rel" fmt "$f" >"$tmp/canonical"
    cmp "$f" "$tmp/canonical"
done
for mode in dev release; do
    case=public
    compile test/blade/ct_verify_public.blade
    check 0
    case=corrupted
    printf 'x' >>"$tmp/image"
    check 8
    for case in field array branch select lookup store loop length divisor dividend shift join backedge stack; do
        compile "test/blade/ct_verify_$case.blade"
        check 8
    done
    for case in ct sha256; do
        compile --nonfunc "$std/$case.blade"
        check 0
    done
    case=hmac
    compile --nonfunc "$std/hmac.blade" "$std/ct.blade" "$std/sha256.blade"
    check 0
    case=hkdf
    set -- "$std/ct.blade" "$std/sha256.blade" "$std/hmac.blade" "$std/hkdf.blade"
    hkdf_entry=test/blade/ct_verify_hkdf.blade
    "$bin/blade_rel" "--mode=$mode" --nonfunc "$@" "$hkdf_entry" -o "$tmp/image"
    check 0
    "$tmp/image"
    # The outputs agree, but branching on even one derived byte is forbidden.
    case=hkdf-secret
    while IFS= read -r line; do
        case $line in
            *'(return 0)'*) printf '%s\n' '      (assert (== (at split 0) (at together 0)))' ;;
        esac
        printf '%s\n' "$line"
    done <"$hkdf_entry" >"$tmp/secret.blade"
    "$bin/blade_rel" "--mode=$mode" --nonfunc "$@" "$tmp/secret.blade" -o "$tmp/image"
    check 8
    "$tmp/image"
    # The erased counter on an uncalled chacha20-xor cannot be certified.
    case=unconstrained-counter
    compile "$std/chacha20.blade"
    check 8
    case=chacha20
    "$bin/blade_rel" "--mode=$mode" --nonfunc "$std/chacha20.blade" \
        test/blade/ct_verify_chacha20.blade -o "$tmp/image"
    check 0
    summary_controls
done
printf 'ct_verified_images=%d ct_rejected_images=%d crypto_modules=5\n' "$verified" "$rejected"
