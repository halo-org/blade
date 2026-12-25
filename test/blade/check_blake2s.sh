#!/bin/sh
# No arguments: cold bootstrap. Pass a bootstrap directory to reuse a build.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
d=$(mktemp -d)
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
bin=${1:-$d/build}
if [ "$#" = 0 ]; then ./bootstrap.sh "$bin"; fi
lib=src/std/blake2s.blade
vectors=test/blade/std_blake2s.blade
entry=test/blade/ct_verify_blake2s.blade
cc=$bin/blade_rel
"$cc" core "$lib" "$vectors" "$entry"
"$cc" audit "$lib" >"$d/audit"
grep -Fxq 'trust Blake2s' "$d/audit"
for src in "$lib" "$vectors" "$entry"; do
    "$cc" fmt "$src" >"$d/fmt"
    cmp "$src" "$d/fmt"
done
# Keep every function in the library subject to the CT audit.
[ "$(grep -c '^  (fn ' "$lib")" = "$(grep -Fxc '    (meta ct true)' "$lib")" ]

# Lower only the public function's structural budget by one step. A strict
# rejection must identify that function and must not publish an image.
reduce=no
while IFS= read -r line; do
    case $line in
        '  (fn blake2s '*) reduce=yes ;;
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

# Also exercise the publication gate on the complete vector runner.
"$cc" build --nonfunc "$lib" "$vectors" -o "$d/gated"
"$d/gated"
for mode in dev release; do
    case $mode in dev) compiler=$bin/blade1 ;; release) compiler=$cc ;; esac
    "$compiler" "--mode=$mode" --nonfunc "$lib" "$vectors" -o "$d/vectors"
    "$d/vectors"
    # Verify the complete library called in both keyed and unkeyed modes.
    # The vector runner branches on test outcomes outside the CT library.
    "$compiler" "--mode=$mode" --nonfunc "$lib" "$entry" -o "$d/ct"
    "$bin/blade1" verify "$d/ct"
    "$cc" verify "$d/ct"
    "$d/ct"
    status=0
    "$compiler" "--mode=$mode" --nonfunc "$d/short.blade" "$entry" \
        -o "$d/rejected" 2>"$d/error" || status=$?
    if [ "$status" != 53 ] || [ -e "$d/rejected" ] || ! grep -Fxq 'steps budget: blake2s' "$d/error"; then
        cat "$d/error" >&2
        echo "$mode: expected rejection of the reduced BLAKE2s step budget" >&2
        exit 1
    fi
done

# Vary one secret at a time. A public length change across the block
# boundary must produce different traces, not just two empty recordings.
"$cc" --mode=trace --nonfunc "$lib" "$vectors" -o "$d/trace"
pairs=0
pair() {
    "$d/trace" "$1" "$2" 2>"$d/a"
    "$d/trace" "$3" "$4" 2>"$d/b"
    [ -s "$d/a" ]
    cmp "$d/a" "$d/b"
    pairs=$((pairs + 1))
}
k=aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa
other=BBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB
left= right= len=0
for n in 0 1 63 64 65 127 128 129; do
    while [ "$len" -lt "$n" ]; do
        left=${left}a right=${right}Z len=$((len + 1))
    done
    pair "$k" "$left" "$other" "$left"
    if [ "$n" -gt 0 ]; then
        pair "$k" "$left" "$k" "$right"
        pair '' "$left" '' "$right"
    fi
    if [ "$n" = 64 ]; then cp "$d/a" "$d/block"; fi
    if [ "$n" = 65 ] && cmp -s "$d/a" "$d/block"; then
        echo 'BLAKE2s: missing public block-count variation' >&2
        exit 1
    fi
done
count=$(grep -Ec '^      [(]call vector( |$)' "$vectors")
[ "$count" -eq 15 ]
printf 'blake2s_vectors=%d blake2s_digest_mutations=%d blake2s_trace_pairs=%d ' \
    "$count" "$((count * 32))" "$pairs"
printf 'blake2s_ct_images=2 blake2s_step_controls=2 blake2s_invalid_lengths=3\n'
