#!/bin/sh
# Cold bootstrap, compile the unmodified audited sources and run both native tiers.
set -eu
case $0 in */*) . "${0%/*}/check_common.sh" ;; *) . ./check_common.sh ;; esac
check_root
require_ct=0
if [ "${1:-}" = --built ]; then shift; else ./bootstrap.sh build; fi
if [ "${1:-}" = --require-ct ]; then require_ct=1; shift; fi
if [ "$#" -gt 0 ]; then printf 'usage: %s [--built] [--require-ct]\n' "$0" >&2; exit 1; fi
check_workspace build/std.XXXXXXXX

repeat() {
    left=$1 repeated=
    while [ "$left" -gt 0 ]; do
        repeated=$repeated$2
        left=$((left - 1))
    done
}

set -- src/std/system/linux.blade src/std/core/ct.blade src/std/crypto/sha256.blade \
       src/std/collections/slab.blade src/std/collections/ring.blade src/std/collections/sort.blade
. test/blade/opaque.sh
open_record Ring RingState <src/std/collections/ring.blade >"$d/ring.blade"
open_record Slab SlabState <src/std/collections/slab.blade >"$d/slab.blade"
private_record build/blade_rel src/std/collections/ring.blade "$d/ring.blade" Ring Ring \
    '(var obj Ring (ring_init)) (var items (array u64 64))' head '(Ring 0 0 items)'
private_record build/blade_rel src/std/collections/slab.blade "$d/slab.blade" Slab Slab \
    '(var obj Slab (slab_init))' mask '(Slab 0)'
storage=test/blade/queue_pages.blade
fresh_build "$d/opaque" build/blade_rel build --nonfunc --invariants \
    src/std/collections/ring.blade src/std/collections/slab.blade "$storage"
fresh_build "$d/plain" build/blade_rel build --nonfunc --invariants \
    "$d/ring.blade" "$d/slab.blade" "$storage"
cmp "$d/opaque" "$d/plain"
"$d/opaque"
for guard in '(assert (< r.size 64))' '(assert (< next 64))' '(assert (> r.size 0))'; do
    change "$guard" '' <src/std/collections/ring.blade >"$d/unsafe.blade"
    for flag in --invariants --nonfunc; do
        expect_status 6 build/blade_rel build "$flag" "$d/unsafe.blade" \
            src/std/collections/slab.blade "$storage" -o "$d/bad" 2>"$d/reason"
        no_output "$d/bad"
        grep -Eq 'Unproved VC: struct invariant (push|pop):' "$d/reason"
    done
done

for mode in dev release trace; do
    fresh_build "$d/$mode" build/blade_rel --mode="$mode" "$@" test/blade/std_test.blade
    if [ "$mode" != trace ]; then
        "$d/$mode" "$d/$mode.file"
        printf blade-io >"$d/expected"
        cmp "$d/expected" "$d/$mode.file"
        expect_status 42 "$d/$mode"
        bytes=$(wc -c <"$d/$mode")
        printf '%s_native_bytes=%s\n' "$mode" "$bytes"
    fi
done

# Compare symbolic index and predicate events, not wall times. Both inputs
# have the same public length but differ at every byte, including the first.
previous=
for n in 1 3 55 56 63 64 65 112 128; do
    repeat "$n" a; "$d/trace" "$repeated" test 2>"$d/left.$n"
    repeat "$n" '?'; "$d/trace" "$repeated" test 2>"$d/right"
    cmp "$d/left.$n" "$d/right"
    bytes=$(wc -c <"$d/left.$n")
    [ "$bytes" -gt 0 ] && [ "$((bytes % 16))" -eq 0 ] || exit 1
    if [ -f "$previous" ]; then
        expect_miss 'Trace failed to distinguish different public lengths' cmp -s "$d/left.$n" "$previous"
    fi
    previous=$d/left.$n
done

# Both vector suites run in Blade without any host crypto implementation.
set -- src/std/core/ct.blade src/std/crypto/sha256.blade src/std/crypto/hmac.blade
hkdf=src/std/crypto/hkdf.blade
for src in "$@" "$hkdf" test/blade/std_hmac.blade test/blade/std_hkdf.blade; do
    build/blade_rel fmt "$src" >"$d/fmt"
    cmp "$src" "$d/fmt"
done
build/blade_rel audit "$@" "$hkdf" >"$d/contracts"
[ -s "$d/contracts" ]
while IFS= read -r line; do
    case $line in
        '(fn '*'(meta ct true)'*) ;;
        '(fn '*|'(axiom '*|'trust '*' (external '*)
            printf 'Unexpected crypto header: %s\n' "$line" >&2
            exit 1 ;;
    esac
done <"$d/contracts"
for mode in dev release trace; do
    fresh_build "$d/hmac.$mode" build/blade_rel --mode="$mode" --nonfunc "$@" test/blade/std_hmac.blade
    fresh_build "$d/hkdf.$mode" build/blade_rel --mode="$mode" --nonfunc "$@" "$hkdf" test/blade/std_hkdf.blade
    if [ "$mode" != trace ]; then
        "$d/hmac.$mode"
        "$d/hkdf.$mode"
    fi
done

trace_base() {
    "$@" 2>"$d/base"
    bytes=$(wc -c <"$d/base")
    [ "$bytes" -gt 0 ] && [ "$((bytes % 16))" -eq 0 ] || exit 1
}

trace_match() {
    "$@" 2>"$d/other"
    cmp "$d/base" "$d/other"
    pairs=$((pairs + 1))
}

# Change only one secret at a time: key contents, message contents, then
# the first byte of both tags. Verify equal nonempty traces in each pair.
pairs=0
for n in 1 20 55 56 63 64 65 131; do
    repeat "$n" a; a=$repeated
    repeat "$n" b; b=$repeated
    trace_base  "$d/hmac.trace" "$a" "$a" 0
    trace_match "$d/hmac.trace" "$b" "$a" 0
    trace_match "$d/hmac.trace" "$a" "$b" 0
    trace_match "$d/hmac.trace" "$a" "$a" 1
done
hmac_pairs=$pairs

# Vary salt, input key material and context independently. Changing only
# the requested output length across a block boundary must change the trace.
pairs=0
for n in 1 32 33 65; do
    repeat "$n" a; a=$repeated
    repeat "$n" b; b=$repeated
    trace_base  "$d/hkdf.trace" "$a" "$a" "$a" "$a"
    trace_match "$d/hkdf.trace" "$b" "$a" "$a" "$a"
    trace_match "$d/hkdf.trace" "$a" "$b" "$a" "$a"
    trace_match "$d/hkdf.trace" "$a" "$a" "$b" "$a"
    if [ "$n" = 65 ]; then
        repeat 64 a
        "$d/hkdf.trace" "$a" "$a" "$a" "$repeated" 2>"$d/other"
        expect_status 1 cmp -s "$d/base" "$d/other"
    fi
done
hkdf_pairs=$pairs

# Verify every unmodified library image. Do not remove CT metadata or
# count refusals as positive proofs. --require-ct makes refusal fatal.
certified=0
for lib in ct sha256 hmac hkdf; do
    case $lib in
        hmac|hkdf)
            set -- src/std/crypto/hmac.blade src/std/core/ct.blade src/std/crypto/sha256.blade
            if [ "$lib" = hkdf ]; then set -- "$@" "$hkdf"; fi ;;
        ct) set -- src/std/core/ct.blade ;;
        sha256) set -- src/std/crypto/sha256.blade ;;
    esac
    fresh_build "$d/$lib.full" build/blade_rel --mode=dev --nonfunc "$@" test/blade/ct_verify_entry.blade
    status=0
    build/blade_rel verify "$d/$lib.full" || status=$?
    case $status in
        0) certified=$((certified + 1)) ;;
        8) printf 'native CT audit: full %s module not certified (verify exit 8)\n' "$lib" >&2 ;;
        *) exit "$status" ;;
    esac
done

# Positive coverage of the supported subset: take a complete, unedited CT
# scalar declaration from each canonical module. Build, verify and execute
# each ELF. These are not certificates for the enclosing array operations.
scalar() (
    file=$1 src=${1##*/} name=$2 invocation=$3 result=$4 copying=0
    {
        printf '(module Scalar (export %s) (import)\n' "$name"
        while IFS= read -r line; do
            case $line in
                "  (fn $name "*) copying=1 ;;
                '  (fn '*) if [ "$copying" = 1 ]; then break; fi ;;
            esac
            if [ "$copying" = 1 ]; then printf '%s\n' "$line"; fi
        done <"src/std/$file.blade"
        printf ')\n'
    } >"$d/word.blade"
    [ "$copying" = 1 ]
    build/blade_rel audit "$d/word.blade" >"$d/header"
    grep -Fq '(meta ct true)' "$d/header"
    printf '(module Probe (export main) (import Scalar) (fn main (params) u64
      (bounds (stack 512) (steps 1024)) (body (return %s))))\n' "$invocation" >"$d/run.blade"
    fresh_build "$d/$src.word" build/blade_rel build "$d/word.blade" "$d/run.blade"
    build/blade_rel verify "$d/$src.word"
    expect_status "$result" "$d/$src.word"
)
scalar core/ct ct_select_u64 '(ct_select_u64 1 19 23)' 19
scalar crypto/sha256 sha-choose '(sha-choose 15 85 170)' 165
scalar crypto/hmac outer-byte '(outer-byte 54)' 92
printf 'hmac_rfc4231=7 hmac_extra_vectors=3 hmac_tag_mutations=432 hmac_trace_pairs=%d\n' "$hmac_pairs"
printf 'hkdf_rfc5869=3 hkdf_prk_mutations=96 hkdf_rejected_lengths=11 hkdf_prefixes=66 hkdf_trace_pairs=%d\n' "$hkdf_pairs"
printf 'native_ct_scalar_verified=3 native_ct_full_verified=%d native_ct_full_refused=%d\n' \
    "$certified" "$((4 - certified))"
if [ "$require_ct" = 1 ] && [ "$certified" != 4 ]; then exit 8; fi

# A missing syscall axiom or an ill-typed variant must fail at compile time;
# valid operations with out-of-range operands must hit a runtime guard.
control() (
    stage=$1 expected=$2 expr=$3
    printf '%s\n' "(module Control (export main) (import Ring)
  (fn not32 (params (x u32)) u32 (uses) (bounds (stack 128) (heap 0) (steps 16))
    (body (return x)))
  (fn main (params) u64 (uses) (bounds (stack 2048) (heap 0) (steps 1024))
    (body (var q Ring (ring_init)) (let r (ref q)) (return $expr))))" >"$d/control.blade"
    set -- build/blade_rel --mode=release src/std/collections/ring.blade "$d/control.blade"
    if [ "$stage" = run ]; then
        fresh_build "$d/control" "$@"
        expect_status "$expected" "$d/control"
    else
        clear_output "$d/control"
        expect_status "$expected" "$@" -o "$d/control" 2>"$d/diagnostic" || {
            while IFS= read -r line; do printf '%s\n' "$line" >&2; done <"$d/diagnostic"
            exit 1
        }
        no_output "$d/control"
    fi
)
control compile 46 '(syscall1 3 0)'
control compile 36 '(payload (pop r) Empty)'
control compile 34 '(Value)'
control run 255 '(payload (pop r) Value)'
control run 255 '(be32 "abcd" 1)'
control run 255 '(ror32 1 32)'
# A declared helper takes precedence over the built-in with the same name.
control run 17 '(not32 17)'
printf 'native_std_modules=8 sha_vectors=4 slab_cycles=16 ring_states=4160 permutations=720 trace_pairs=9 negative_controls=22\n'
