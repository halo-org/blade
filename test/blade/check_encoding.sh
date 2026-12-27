#!/bin/sh
case $0 in */*) . "${0%/*}/unit_common.sh" ;; *) . ./unit_common.sh ;; esac
lib=src/std/encoding.blade
test=test/blade/std_encoding.blade
proof=test/blade/ct_verify_encoding.blade
./check.sh --built "$bin" "$lib" "$test" >"$d/audit"
./check.sh --built "$bin" "$lib" "$proof" >"$d/ct-audit"
for file in "$lib" "$proof"; do
    check_ct_metadata "$file"
done

# The CT harness calls every API. Use the entire unmodified library, not
# the non-CT vector assertions, for the native constant-time certificate.
verified=0
for mode in dev release; do
    rm -f "$d/proof" "$d/test"
    case $mode in dev) cc=$bin/blade1 ;; release) cc=$bin/blade_rel ;; esac
    "$cc" --mode="$mode" --nonfunc "$lib" "$proof" -o "$d/proof"
    verify_both 0 "$d/proof"
    verified=$((verified + 2))
    "$d/proof"
    "$cc" --mode="$mode" --nonfunc "$lib" "$test" -o "$d/test"
    "$d/test"
done
rm -f "$d/test"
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
expect_miss 'missing length variation' cmp -s "$d/one" "$d/ref"
compare ab 6162 YWI=
compare fo 666f Zm9=
compare fo 66g0 ABCD
reference foo 666f6f Zm9v
compare abc 616263 YWJj
compare foo 000000 ====
reference foobar 666f6f626172 Zm9vYmFy
compare abcdef 616263646566 YWJjZGVm
compare foobar FFFFFFFFFFFF Zm9vYmF!

# The arithmetic proof must reject a non-bit mask, independently of the
# vector tests. Ignoring one padding bit instead compiles but accepts Zh==.
"$bin/blade_rel" audit --status "$lib" >"$d/status"
grep -Fq 'ensures [proved] (<= result 1)' "$d/status"
change '(return (u64 (< offset width)))' '(return (+ 1 (u64 (< offset width))))' \
    <"$lib" >"$d/mask.blade"
status 6 "$bin/blade_rel" audit --status "$d/mask.blade" 2>"$d/err"
grep -Fxq 'Unproved VC: ensures in-range: <=' "$d/err"
change '(& second-value LowNibble)' '(& second-value 14)' <"$lib" >"$d/padding.blade"
fresh_build "$d/padding" "$bin/blade_rel" build --nonfunc "$d/padding.blade" "$test"
status 255 "$d/padding"

printf 'encoding_rfc_vectors=14 encoding_alphabet_bytes=512 encoding_ct_verified=%d encoding_trace_pairs=%d\n' \
    "$verified" "$pairs"
