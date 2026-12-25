#!/bin/sh
# Check native images, not program output. Never execute a mutated ELF.
set -eu
export CDPATH=
if [ "${1:-}" = --built ]; then shift; fi
if [ "$#" -gt 1 ]; then echo 'usage: check_verify_sweep.sh [--built] [DIR]' >&2; exit 2; fi
. "${0%/*}/unit_common.sh"
certified=0 gaps=0 controls=0

verify() {
    for verifier in "$bin/blade1" "$bin/blade_rel"; do
        rc=0
        "$verifier" verify "$2" || rc=$?
        [ "$rc" = "$1" ] || fail "$case_name: $verifier verify $2 expected $1, got $rc"
    done
}

# Check the original opcode before flipping one bit in a fresh copy.
flip() {
    dd if="$1" bs=1 skip="$2" count=1 >"$d/old" 2>/dev/null
    printf '%b' "$3" | cmp - "$d/old" || fail "$case_name: unexpected opcode at $2"
    cat "$1" >"$d/bad"
    printf '%b' "$4" | dd of="$d/bad" bs=1 seek="$2" conv=notrunc 2>/dev/null
    verify 8 "$d/bad"
    controls=$((controls + 1))
}

# Dev emits the image for independent verification. Audited Release must
# refuse publication on the same gaps. Raw --mode=release is not a substitute.
sweep() {
    case_name=$1 expected=$2
    shift 2
    dev=$d/${case_name##*/}.dev release=$d/${case_name##*/}.build
    rm -f "$dev" "$release"
    status 0 "$bin/blade1" --mode=dev "$@" -o "$dev"
    verify "$expected" "$dev"
    status "$expected" "$blade" build "$@" -o "$release"
    if [ "$expected" = 8 ]; then
        [ ! -e "$release" ] || fail "$case_name: published rejected image"
        printf 'verify_gap=%s dev=8 build=8\n' "$case_name"
        gaps=$((gaps + 1))
        return
    fi
    verify 0 "$release"
    certified=$((certified + 1))
    case $case_name in examples/*)
        for image in "$dev" "$release"; do
            flip "$image" 127 '\0350' '\0351' # entry CALL -> JMP
            flip "$image" 198 '\0125' '\0124' # first function PUSH RBP -> PUSH RSP
        done ;;
    esac
}

# For Metal the native image is the host program, not its Multiboot guest.
lib=src/std
for file in examples/*.blade examples/unikernel/metal.blade; do
    case ${file##*/} in
        b2sum.blade) set -- "$lib/blake2s.blade" ;;
        sha256sum.blade) set -- "$lib/sha256.blade" ;;
        fizzbuzz.blade|hexdump.blade|nl.blade) set -- "$lib/io.blade" ;;
        *) set -- ;;
    esac
    sweep "$file" 0 --nonfunc "$file" "$@"
done

# Distinguish the module with a minimal entry from a closed CT harness
# supplying public arguments and from the full functional test program.
t=test/blade
for file in "$lib"/*.blade; do
    name=${file##*/}
    case $name in
        aead_stream.blade) set -- "$lib/chacha20.blade" "$lib/ct.blade" "$lib/sha256.blade" \
            "$lib/hmac.blade" "$lib/hkdf.blade" ;;
        ed25519.blade) set -- "$lib/ct.blade" "$lib/sha512.blade" ;;
        hkdf.blade) set -- "$lib/ct.blade" "$lib/sha256.blade" "$lib/hmac.blade" ;;
        hmac.blade) set -- "$lib/ct.blade" "$lib/sha256.blade" ;;
        *) set -- ;;
    esac
    set -- "$@" "$file"
    # These native-only probes isolate the image audit from --nonfunc.
    # Empty entries supply no public counters. Payload enums and recursive
    # sort have separate coverage gaps in the native audit.
    case $name in
        aead_stream.blade|chacha20.blade|linux.blade|ring.blade|slab.blade|sort.blade) want=8 ;;
        *) want=0 ;;
    esac
    sweep "$file" "$want" "$@" "$t/ct_verify_entry.blade"
    case $name in
        aead_stream.blade|blake2s.blade|chacha20.blade|ed25519.blade|encoding.blade|\
        hkdf.blade|sha512.blade|x25519.blade)
            sweep "ct_verify_$name" 0 --nonfunc "$@" "$t/ct_verify_$name" ;;
    esac
    case $name in
        ct.blade|linux.blade|ring.blade|sha256.blade|slab.blade|sort.blade) continue ;;
        chacha20.blade|hmac.blade) want=8 ;;
        *) want=0 ;;
    esac
    sweep "std_$name" "$want" --nonfunc "$@" "$t/std_$name"
done

# Use the actual aggregate and compatibility harnesses with their own inputs.
set -- "$lib/linux.blade" "$lib/ct.blade" "$lib/sha256.blade" "$lib/slab.blade" \
    "$lib/ring.blade" "$lib/sort.blade"
sweep std_test 8 "$@" "$t/std_test.blade"
sweep std_stress 8 "$@" "$lib/io.blade" "$lib/hmac.blade" "$lib/chacha20.blade" "$t/std_stress.blade"
"$blade" --mode=release src/lex.blade src/parse.blade "$t/lower_std.blade" -o "$d/lower"
for file do "$d/lower" <"$file" >"$d/${file##*/}"; done
sweep std_lowered 8 "$d"/*.blade "$t/ops.blade" "$t/support.blade" "$t/std.blade"
expose std/linux decode
expose std/sha256 K
set -- "$t/library_reference.blade" "$t/support.blade"
sweep library_controls 8 "$lib/ct.blade" "$lib/slab.blade" "$lib/ring.blade" "$lib/sort.blade" \
    "$d/linux.blade" "$d/sha256.blade" "$@" "$t/library_controls.blade"
sweep library_trace 8 "$lib/ct.blade" "$lib/sha256.blade" "$@" "$t/library_trace.blade"
printf 'verify_sweep_cases=%d certified_images=%d gap_cases=%d tampered_images=%d\n' \
    "$((certified + gaps))" "$((2 * certified))" "$gaps" "$controls"
