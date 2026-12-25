#!/bin/sh
# Supply a bootstrap directory or build one from scratch.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
d=$(mktemp -d)
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
bin=${1:-$d/build}
if [ "$#" = 0 ]; then ./bootstrap.sh "$bin"; fi
cc=$bin/blade_rel
lib=src/std/sha512.blade
vectors=test/blade/std_sha512.blade
entry=test/blade/ct_verify_sha512.blade
"$cc" core "$lib" "$vectors" "$entry"
"$cc" audit "$lib" >"$d/audit"
grep -Fxq 'trust Sha512' "$d/audit"
[ "$(grep -c '^  (fn ' "$lib")" = "$(grep -Fxc '    (meta ct true)' "$lib")" ]
for src in "$lib" "$vectors" "$entry"; do
    "$cc" fmt "$src" >"$d/fmt"
    cmp "$src" "$d/fmt"
done

# Give SHA-512 one step less than its structural cost. Separately, halve
# the compression function's stack budget without changing any code.
shorten() {
    target=no
    while IFS= read -r line; do
        case $line in
            "  (fn $1 "*) target=yes ;;
            '    (bounds '*)
                if [ "$target" = yes ]; then
                    steps=${line##* }
                    steps=${steps%%')'*}
                    stack=${line#*'(stack '}
                    stack=${stack%%')'*}
                    case $2 in
                        steps) steps=$((steps - 1)) ;;
                        stack) stack=$((stack / 2)) ;;
                    esac
                    printf '    (bounds (stack %d) (steps %d))\n' "$stack" "$steps"
                    target=no
                    continue
                fi ;;
        esac
        printf '%s\n' "$line"
    done <"$lib"
}
shorten sha512 steps >"$d/steps.blade"
shorten compress stack >"$d/stack.blade"

# The two SHA-512 outputs agree, but a branch on those bytes is secret.
while IFS= read -r line; do
    case $line in
        *'(assert (sha384 msg small))'*) line='      (assert (== (at out 0) (at split 0)))' ;;
    esac
    printf '%s\n' "$line"
done <"$entry" >"$d/secret.blade"

verify() {
    for verifier in "$bin/blade1" "$cc"; do
        status=0
        "$verifier" verify "$2" || status=$?
        if [ "$status" != "$1" ]; then
            echo "$verifier verify $2: expected $1, got $status" >&2
            exit 1
        fi
    done
}

# Enforce publication as well as independent verification of both tiers.
"$cc" build --nonfunc "$lib" "$vectors" -o "$d/gated"
"$d/gated"
"$cc" build --nonfunc "$lib" "$entry" -o "$d/closed"
verify 0 "$d/closed"
"$d/closed"
for mode in dev release; do
    case $mode in dev) compiler=$bin/blade1 ;; release) compiler=$cc ;; esac
    "$compiler" "--mode=$mode" --nonfunc "$lib" "$vectors" -o "$d/vectors"
    "$d/vectors"
    "$compiler" "--mode=$mode" --nonfunc "$lib" "$entry" -o "$d/ct"
    verify 0 "$d/ct"
    "$d/ct"
    printf 'x' >>"$d/ct"
    verify 8 "$d/ct"
    "$compiler" "--mode=$mode" --nonfunc "$lib" "$d/secret.blade" -o "$d/secret"
    "$d/secret"
    verify 8 "$d/secret"
    "$compiler" "--mode=$mode" --nonfunc "$d/stack.blade" "$entry" -o "$d/stack"
    verify 8 "$d/stack"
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
    bytes=$(wc -c <"$d/a")
    [ "$bytes" -gt 0 ] && [ "$((bytes % 16))" -eq 0 ] || exit 1
    cmp "$d/a" "$d/b"
    cmp "$d/a" "$d/c"
    pairs=$((pairs + 2))
    if [ "$len" = 111 ]; then cp "$d/a" "$d/short"; fi
    if [ "$len" = 112 ] && cmp -s "$d/a" "$d/short"; then
        echo 'Missing SHA-512 trace variation across the padding boundary' >&2
        exit 1
    fi
done
count=$(grep -Ec '^      [(]call vector( |$)' "$vectors")
[ "$count" -eq 16 ]
printf 'sha512_vectors=%d sha512_mutations=%d sha512_splits=257 sha512_invalid_lengths=5 ' \
    "$count" "$((8 * (64 + 48)))"
printf 'sha512_trace_pairs=%d sha512_ct_images=2 sha512_controls=8\n' "$pairs"
