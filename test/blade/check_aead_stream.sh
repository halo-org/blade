#!/bin/sh
case $0 in */*) . "${0%/*}/unit_common.sh" ;; *) . ./unit_common.sh ;; esac
lib=src/std/aead_stream.blade
vectors=test/blade/std_aead_stream.blade
entry=test/blade/ct_verify_aead_stream.blade
set -- src/std/ct.blade src/std/sha256.blade src/std/hmac.blade src/std/hkdf.blade \
    src/std/chacha20.blade
./check.sh --built "$bin" "$@" "$lib" "$entry" >"$d/ct-audit"
./check.sh --built "$bin" "$@" "$lib" "$vectors" >"$d/audit"
for audit in "$d/ct-audit" "$d/audit"; do
    grep -Fxq 'trust AeadStream' "$audit"
done
for src in "$@" "$lib" "$entry"; do
    check_ct_metadata "$src"
done

# Lower the exact stream-open step bound by one. The strict checker must
# reject the caller cost before it publishes an image.
lower_bound stream-open steps <"$lib" >"$d/short.blade"

checks=0 controls=0
verify() {
    verify_both 0 "$1"
    checks=$((checks+2))
}
for mode in --mode=dev build --mode=release; do
    rm -f "$d/ct" "$d/test"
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
    if [ "$n" = 65 ]; then
        expect_miss 'missing public-length trace variation' cmp -s "$d/block" "$d/reference"
    fi
done
printf 'stream_vectors=6 stream_sizes=132 stream_bit_flips=232 stream_trace_pairs=%d ' "$pairs"
printf 'stream_verifications=%d stream_step_controls=%d\n' "$checks" "$controls"
