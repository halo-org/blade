#!/bin/sh
# Verify the CT closure separately from the deterministic network tests.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
bin=${1:-build}
if [ ! -x "$bin/blade_rel" ]; then ./bootstrap.sh "$bin"; fi
d=$(mktemp -d "$bin/noise.XXXXXXXX")
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
lib=src/std/noise.blade
entry=test/blade/ct_verify_noise.blade
vectors=test/blade/std_noise.blade
set -- src/std/ct.blade src/std/sha256.blade src/std/hmac.blade src/std/hkdf.blade \
    src/std/x25519.blade src/std/chacha20.blade
./check.sh --built "$bin" "$@" "$lib" "$entry" "$vectors" >"$d/audit"
grep -Fxq 'trust Noise' "$d/audit"
if grep -Eq 'linux|\(trust |\(heap [1-9]' "$lib"; then exit 1; fi
for src in "$@" "$lib" "$entry"; do
    test "$(grep -c '^  (fn ' "$src")" -eq "$(grep -Fxc '    (meta ct true)' "$src")"
done

# Try one less step or byte in a fresh source copy. Keep the actual
# program and both native verifiers unchanged.
reduce() {
    selected=no
    while IFS= read -r line; do
        case $line in
            "  (fn $1 "*|"  (fn $1") selected=yes ;;
            '    (bounds '*)
                if [ "$selected" = yes ]; then
                    stack=${line#*'(stack '}
                    stack=${stack%%')'*}
                    steps=${line##* }
                    steps=${steps%%')'*}
                    case $2 in
                        steps) steps=$((steps-1)) ;;
                        stack) stack=$((stack-1)) ;;
                    esac
                    printf '    (bounds (stack %d) (steps %d))\n' "$stack" "$steps"
                    selected=no
                    continue
                fi ;;
        esac
        printf '%s\n' "$line"
    done <"$lib" >"$d/short.blade"
}

check_image() {
    "$bin/blade1" verify "$1"
    "$bin/blade_rel" verify "$1"
    "$1"
}

ct=0 dst=0 steps_count=0 stack_count=0
for tier in --mode=dev build --mode=release; do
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
        reduce "$fn" steps
        status=0
        "$cc" "$tier" --nonfunc "$@" "$d/short.blade" "$entry" -o "$d/bad" 2>"$d/err" || status=$?
        [ "$status" = 53 ] && [ ! -e "$d/bad" ] || exit 1
        grep -Fxq "steps budget: $fn" "$d/err"
        steps_count=$((steps_count+1))
    done
    # Stacks bound the maximum across all three code generators. Check
    # one exact peak for each: the nonce helper and the larger tuned receiver.
    fn=prepare
    if [ "$tier" = --mode=release ]; then fn=noise-accept; fi
    reduce "$fn" stack
    status=0
    if [ "$tier" = build ]; then
        "$cc" build --nonfunc "$@" "$d/short.blade" "$entry" -o "$d/bad" || status=$?
        [ ! -e "$d/bad" ]
    else
        "$cc" "$tier" --nonfunc "$@" "$d/short.blade" "$entry" -o "$d/candidate"
        "$cc" verify "$d/candidate" || status=$?
    fi
    [ "$status" = 8 ] || { echo "expected stack rejection: $fn" >&2; exit 1; }
    stack_count=$((stack_count+1))
done
# One bit per flight byte and all 168 record bits. Drop every proper
# prefix's suffix and retry 16..20 byte records with a matching output.
printf 'noise_vectors=8 noise_flips=264 noise_truncations=122 '
printf 'noise_ct_images=%d noise_dst_images=%d noise_step_controls=%d noise_stack_controls=%d\n' \
    "$ct" "$dst" "$steps_count" "$stack_count"
