#!/bin/sh
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
bin=${1:-build}
if [ ! -x "$bin/blade_rel" ]; then ./bootstrap.sh "$bin"; fi
d=$(mktemp -d "$bin/encoding.XXXXXXXX")
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
lib=src/std/encoding.blade
test=test/blade/std_encoding.blade
proof=test/blade/ct_verify_encoding.blade
./check.sh --built "$bin" "$lib" "$test" >"$d/audit"
./check.sh --built "$bin" "$lib" "$proof" >"$d/ct-audit"
for file in "$lib" "$proof"; do
    [ "$(grep -c '^  (fn ' "$file")" = "$(grep -c '^    (meta ct true)' "$file")" ]
done

# The CT harness calls every API. Use the entire unmodified library, not
# the non-CT vector assertions, for the native constant-time certificate.
verified=0
for mode in dev release; do
    case $mode in dev) cc=$bin/blade1 ;; release) cc=$bin/blade_rel ;; esac
    "$cc" --mode="$mode" --nonfunc "$lib" "$proof" -o "$d/proof"
    for verifier in "$bin/blade1" "$bin/blade_rel"; do
        "$verifier" verify "$d/proof"
        verified=$((verified + 1))
    done
    "$d/proof"
    "$cc" --mode="$mode" --nonfunc "$lib" "$test" -o "$d/test"
    "$d/test"
done
"$bin/blade_rel" build --nonfunc "$lib" "$test" -o "$d/test"
"$d/test"

# Predicate and index traces must depend on the public lengths, never on
# the input bytes, validity, padding characters or unused trailing bits.
"$bin/blade_rel" --mode=trace --nonfunc "$lib" "$test" -o "$d/trace"
pairs=0
reference() {
    "$d/trace" "$@" 2>"$d/ref"
    [ -s "$d/ref" ]
}
compare() {
    "$d/trace" "$@" 2>"$d/other"
    cmp "$d/ref" "$d/other"
    pairs=$((pairs + 1))
}
reference f 66 Zg==
compare a 61 YQ==
compare f 66 Zh==
compare f FF ==Zg
cp "$d/ref" "$d/one"
reference fo 666f Zm8=
if cmp -s "$d/one" "$d/ref"; then echo 'missing length variation' >&2; exit 1; fi
compare ab 6162 YWI=
compare fo 666f Zm9=
compare fo 66g0 ABCD
reference foo 666f6f Zm9v
compare abc 616263 YWJj
compare foo 000000 ====
reference foobar 666f6f626172 Zm9vYmFy
compare abcdef 616263646566 YWJjZGVm
compare foobar FFFFFFFFFFFF Zm9vYmF!

printf 'encoding_rfc_vectors=14 encoding_alphabet_bytes=512 encoding_ct_verified=%d encoding_trace_pairs=%d\n' \
    "$verified" "$pairs"
