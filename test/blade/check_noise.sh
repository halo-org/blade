#!/bin/sh
# Verify the CT closure separately from the deterministic network tests.
case $0 in */*) . "${0%/*}/unit_common.sh" ;; *) . ./unit_common.sh ;; esac
lib=src/std/noise.blade
entry=test/blade/ct_verify_noise.blade
vectors=test/blade/std_noise.blade
set -- src/std/ct.blade src/std/sha256.blade src/std/hmac.blade src/std/hkdf.blade \
    src/std/x25519.blade src/std/chacha20.blade
./check.sh --built "$bin" "$@" "$lib" "$entry" >"$d/ct-audit"
./check.sh --built "$bin" "$@" "$lib" "$vectors" >"$d/audit"
for audit in "$d/ct-audit" "$d/audit"; do
    grep -Fxq 'trust Noise' "$audit"
done
expect_miss 'unexpected capability in Noise' grep -Eq 'linux|\(trust |\(heap [1-9]' "$lib"
for src in "$@" "$lib" "$entry"; do
    check_ct_metadata "$src"
done

check_image() {
    verify_both 0 "$1"
    "$1"
}

ct=0 dst=0 steps_count=0 stack_count=0
for tier in --mode=dev build --mode=release; do
    rm -f "$d/ct" "$d/dst" "$d/candidate"
    cc=$bin/blade_rel
    if [ "$tier" = --mode=dev ]; then cc=$bin/blade1; fi
    "$cc" "$tier" --nonfunc "$@" "$lib" "$entry" -o "$d/ct"
    check_image "$d/ct"
    ct=$((ct+1))
    # Ordinary test assertions can lower to instructions outside TVal's
    # subset under tuned Release. Require both audited tiers for DST.
    if [ "$tier" != --mode=release ]; then
        "$cc" "$tier" --nonfunc "$@" "$lib" "$vectors" -o "$d/dst"
        check_image "$d/dst"
        dst=$((dst+1))
    fi
    for fn in noise-init noise-first noise-accept noise-reply noise-complete \
              noise-seal noise-open noise-close; do
        lower_bound "$fn" steps <"$lib" >"$d/short.blade"
        status=0
        "$cc" "$tier" --nonfunc "$@" "$d/short.blade" "$entry" -o "$d/bad" 2>"$d/err" || status=$?
        [ "$status" = 53 ] && [ ! -e "$d/bad" ] || exit 1
        grep -Fxq "steps budget: $fn" "$d/err"
        steps_count=$((steps_count+1))
    done
    # The frame ABI reaches the declared peak in prepare.
    fn=prepare
    lower_bound "$fn" stack <"$lib" >"$d/short.blade"
    status=0
    if [ "$tier" = --mode=release ]; then
        reject_release "$cc" "$d/bad" --nonfunc "$@" "$d/short.blade" "$entry" 2>"$d/err"
    elif [ "$tier" = build ]; then
        "$cc" build --nonfunc "$@" "$d/short.blade" "$entry" -o "$d/bad" 2>"$d/err" || status=$?
        [ ! -e "$d/bad" ]
    else
        "$cc" "$tier" --nonfunc "$@" "$d/short.blade" "$entry" -o "$d/candidate"
        [ -s "$d/candidate" ]
        "$cc" verify "$d/candidate" 2>"$d/err" || status=$?
    fi
    if [ "$tier" != --mode=release ] && [ "$status" != 8 ]; then
        echo "expected stack rejection: $fn" >&2; exit 1
    fi
    grep -Fq 'CFG peak requires' "$d/err"
    stack_count=$((stack_count+1))
done
# One bit per flight byte and all 168 record bits. Drop every proper
# prefix's suffix and retry 16..20 byte records with a matching output.
printf 'noise_vectors=8 noise_flips=264 noise_truncations=122 '
printf 'noise_ct_images=%d noise_dst_images=%d noise_step_controls=%d noise_stack_controls=%d\n' \
    "$ct" "$dst" "$steps_count" "$stack_count"
