#!/bin/sh
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
bin=${1:-build}
if [ ! -x "$bin/blade_rel" ]; then ./bootstrap.sh "$bin"; fi
d=$(mktemp -d "$bin/aead-stream.XXXXXXXX")
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
lib=src/std/aead_stream.blade
vectors=test/blade/std_aead_stream.blade
entry=test/blade/ct_verify_aead_stream.blade
set -- src/std/ct.blade src/std/sha256.blade src/std/hmac.blade src/std/hkdf.blade \
    src/std/chacha20.blade
./check.sh --built "$bin" "$@" "$lib" "$entry" "$vectors" >"$d/audit"
grep -Fxq 'trust AeadStream' "$d/audit"
for src in "$@" "$lib" "$entry"; do
    test "$(grep -c '^  (fn ' "$src")" -eq "$(grep -Fxc '    (meta ct true)' "$src")"
done

# Lower the exact stream-open step bound by one. The strict checker must
# reject the caller cost before it publishes an image.
reduce=no
while IFS= read -r line; do
    case $line in
        '  (fn stream-open'*) reduce=yes ;;
        '    (bounds '*)
            if [ "$reduce" = yes ]; then
                steps=${line##* }
                steps=${steps%%')'*}
                printf '%s %d))\n' "${line% *}" "$((steps-1))"
                reduce=no
                continue
            fi ;;
    esac
    printf '%s\n' "$line"
done <"$lib" >"$d/short.blade"

checks=0 controls=0
verify() {
    "$bin/blade1" verify "$1"
    "$bin/blade_rel" verify "$1"
    checks=$((checks+2))
}
for mode in --mode=dev build --mode=release; do
    cc=$bin/blade_rel
    if [ "$mode" = --mode=dev ]; then cc=$bin/blade1; fi
    # Require both native verifiers for all three all-CT images.
    "$cc" "$mode" --nonfunc "$@" "$lib" "$entry" -o "$d/ct"
    verify "$d/ct"
    "$d/ct"
    # The ordinary vector driver also runs under tuned Release, whose
    # non-CT code can use instructions outside the audit subset.
    "$cc" "$mode" --nonfunc "$@" "$lib" "$vectors" -o "$d/test"
    if [ "$mode" != --mode=release ]; then verify "$d/test"; fi
    "$d/test"
    status=0
    "$cc" "$mode" --nonfunc "$@" "$d/short.blade" "$entry" -o "$d/bad" 2>"$d/err" || status=$?
    test "$status" -eq 53 && test ! -e "$d/bad" || exit 1
    grep -Fxq 'steps budget: stream-open' "$d/err"
    controls=$((controls+1))
done

# The CT trace records branches and memory positions, not elapsed time.
"$bin/blade_rel" --mode=trace --nonfunc "$@" "$lib" "$vectors" -o "$d/trace"
pairs=0
pair() {
    "$d/trace" "$@" 2>"$d/other"
    cmp "$d/reference" "$d/other"
    pairs=$((pairs+1))
}
key=aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa
other=BBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB
left= right= size=0
for n in 0 1 16 64 65 129; do
    while [ "$size" -lt "$n" ]; do
        left=${left}a right=${right}Z size=$((size+1))
    done
    "$d/trace" "$key" "$left" 0 2>"$d/reference"
    test -s "$d/reference"
    pair "$other" "$left" 0
    if [ "$n" -gt 0 ]; then pair "$key" "$right" 0; fi
    pair "$key" "$left" 1
    pair "$key" "$left" 2
    if [ "$n" = 64 ]; then cp "$d/reference" "$d/block"; fi
    if [ "$n" = 65 ] && cmp -s "$d/block" "$d/reference"; then
        echo 'missing public-length trace variation' >&2
        exit 1
    fi
done
printf 'stream_vectors=6 stream_sizes=132 stream_bit_flips=232 stream_trace_pairs=%d ' "$pairs"
printf 'stream_verifications=%d stream_step_controls=%d\n' "$checks" "$controls"
