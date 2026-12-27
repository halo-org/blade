#!/bin/sh
# Audit examples, stdlib modules and test harnesses with both verifiers.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; *) cd ../.. ;; esac
. test/blade/check_common.sh
bin=${1:-build}
blade=$bin/blade_rel
if [ ! -x "$bin/blade1" ] || [ ! -x "$blade" ]; then ./bootstrap.sh "$bin"; fi
d=$(mktemp -d "$bin/verify-sweep.XXXXXXXX")
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM

certified=0
gaps=0
controls=0

fail() {
    printf 'FAIL %s\n' "$1" >&2
    exit 1
}

status() {
    want=$1
    shift
    rc=0
    "$@" >/dev/null 2>&1 || rc=$?
    [ "$rc" = "$want" ] || fail "$case_name: expected status $want, got $rc ($*)"
}

expose() {
    changed=0
    while IFS= read -r line || [ -n "$line" ]; do
        case $line in
            '  (export '*')')
                changed=$((changed+1))
                printf '%s %s)\n' "${line%)}" "$2" ;;
            *) printf '%s\n' "$line" ;;
        esac
    done <"src/$1.blade" >"$d/${1##*/}.blade"
    [ "$changed" -eq 1 ] || fail "expected one export list in $1"
}

# Check both sides of the edit. With a pipeline only the last command's
# status would be visible, and dd can succeed even on empty input.
check_byte() {
    dd if="$1" bs=1 skip="$2" count=1 >"$d/byte" 2>/dev/null
    printf '%b' "$3" >"$d/want"
    cmp "$d/want" "$d/byte" || fail "$case_name: unexpected opcode at $2"
}

flip() {
    check_byte "$1" "$2" "$3"
    cat "$1" >"$d/bad"
    printf '%b' "$4" >"$d/new"
    dd of="$d/bad" bs=1 seek="$2" conv=notrunc <"$d/new" 2>/dev/null
    check_byte "$d/bad" "$2" "$4"
    verify_both 8 "$d/bad"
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
    [ -s "$dev" ] || fail "$case_name: missing Dev image"
    verify_both "$expected" "$dev"
    status "$expected" "$blade" build "$@" -o "$release"
    if [ "$expected" = 8 ]; then
        [ ! -e "$release" ] || fail "$case_name: published rejected image"
        printf 'verify_gap=%s dev=8 build=8\n' "$case_name"
        gaps=$((gaps + 1))
        return
    fi
    verify_both 0 "$release"
    certified=$((certified + 1))
    case $case_name in examples/*|test/integration/cli/*)
        for image in "$dev" "$release"; do
            flip "$image" 127 '\0350' '\0351' # entry CALL -> JMP
            first=198
            if [ "$image" = "$release" ]; then
                dd if="$image" bs=1 skip=166 count=2 >"$d/start" 2>/dev/null
                printf '\127\303' >"$d/compact"
                if cmp -s "$d/start" "$d/compact"; then first=168; fi
            fi
            flip "$image" "$first" '\0125' '\0124' # first function PUSH RBP -> PUSH RSP
        done ;;
    esac
}

lib=src/std
sweep examples/meter/main.blade 0 --nonfunc examples/meter/main.blade examples/meter/meter.blade
# For Metal the native image is the host program, not its Multiboot guest.
for file in examples/*.blade test/integration/cli/*.blade examples/unikernel/metal.blade; do
    case ${file##*/} in
        metal.blade) sweep "$file" 0 --nonfunc examples/unikernel/image.blade "$file"; continue ;;
        b2sum.blade) set -- "$lib/crypto/blake2s.blade" ;;
        sha256sum.blade) set -- "$lib/crypto/sha256.blade" ;;
        fizzbuzz.blade|nl.blade) set -- "$lib/encoding/io.blade" "$lib/entry/stream.blade" ;;
        hexdump.blade) set -- "$lib/entry/stream.blade" ;;
        *) set -- ;;
    esac
    sweep "$file" 0 --nonfunc "$file" "$@" "$lib/system/host.blade" "$lib/entry/host_linux.blade"
done

# Distinguish the module with a minimal entry from a closed CT harness
# supplying public arguments and from the full functional test program.
t=test/blade
for file in "$lib"/*/*.blade; do
    case $file in "$lib"/entry/*) continue ;; esac
    name=${file##*/}
    case $name in
        aead_stream.blade) set -- "$lib/crypto/chacha20.blade" "$lib/core/ct.blade" "$lib/crypto/sha256.blade" \
            "$lib/crypto/hmac.blade" "$lib/crypto/hkdf.blade" ;;
        cbor.blade|json.blade|websocket.blade) set -- "$lib/encoding/utf8.blade" ;;
        property.blade) set -- "$lib/testing/generators.blade" test/property/property.blade ;;
        fd_io.blade|property_cli.blade) set -- "$lib/encoding/io.blade" ;;
        host_linux.blade|host_mem.blade) set -- "$lib/system/host.blade" "$lib/system/host_data.blade" ;;
        config.blade) set -- "$lib/encoding/io.blade" "$lib/encoding/utf8.blade" ;;
        ed25519.blade) set -- "$lib/core/ct.blade" "$lib/crypto/sha512.blade" ;;
        hkdf.blade) set -- "$lib/core/ct.blade" "$lib/crypto/sha256.blade" "$lib/crypto/hmac.blade" ;;
        hmac.blade) set -- "$lib/core/ct.blade" "$lib/crypto/sha256.blade" ;;
        kdf.blade) set -- "$lib/core/ct.blade" "$lib/crypto/sha256.blade" "$lib/crypto/hmac.blade" \
            "$lib/crypto/sha512.blade" ;;
        noise.blade) set -- "$lib/core/ct.blade" "$lib/crypto/x25519.blade" "$lib/crypto/sha256.blade" \
            "$lib/crypto/hmac.blade" "$lib/crypto/hkdf.blade" "$lib/crypto/chacha20.blade" ;;
        reactor.blade) set -- "$lib/encoding/frames.blade" ;;
        token.blade) set -- "$lib/core/ct.blade" "$lib/crypto/sha512.blade" "$lib/crypto/ed25519.blade" \
            "$lib/encoding/encoding.blade" ;;
        *) set -- ;;
    esac
    set -- "$@" "$file"
    # These native-only probes isolate the image audit from --nonfunc.
    # Empty entries supply no public counters for CT routines with public
    # loop bounds, so those four modules require closed CT harnesses below.
    case $name in
        aead_stream.blade|chacha20.blade|kdf.blade|noise.blade) want=8 ;;
        *) want=0 ;;
    esac
    sweep "$file" "$want" "$@" "$t/ct_verify_entry.blade"
    case $name in
        aead_stream.blade|blake2s.blade|chacha20.blade|ed25519.blade|encoding.blade|\
        hkdf.blade|kdf.blade|noise.blade|sha512.blade|token.blade|x25519.blade)
            sweep "ct_verify_$name" 0 --nonfunc "$@" "$t/ct_verify_$name" ;;
    esac
    case $name in
        ct.blade|frames.blade|linux.blade|reactor.blade|ring.blade|sha256.blade|slab.blade)
            continue ;;
        # The property harness covers Generators, the CLI runs with the decimal oracle.
        generators.blade) continue ;;
        property_cli.blade)
            sweep decimal-property 0 --nonfunc "$@" "$lib/testing/generators.blade" \
                "$lib/testing/property.blade" test/property/io.blade
            continue ;;
        io.blade) sweep std_io.blade 0 --nonfunc "$@" "$lib/system/fd_io.blade" "$t/std_io.blade"; continue ;;
        # FdIo is replayed with Io, and both host providers exercise Host and HostData.
        fd_io.blade|host.blade|host_data.blade) continue ;;
        host_linux.blade|host_mem.blade)
            sweep "std_$name" 0 --nonfunc "$@" "$t/std_host.blade" "$t/std_$name"
            continue ;;
        io_uring.blade)
            sweep "std_$name" 0 "$@" "$t/std_$name"
            continue ;;
        json.blade)
            sweep "std_$name" 0 --nonfunc "$@" "$lib/encoding/io.blade" "$t/std_$name"
            continue ;;
        sort.blade)
            sweep "std_sort_u64.blade" 0 --nonfunc "$@" "$t/std_sort_u64.blade"
            continue ;;
        chacha20.blade) want=8 ;;
        *) want=0 ;;
    esac
    sweep "std_$name" "$want" --nonfunc "$@" "$t/std_$name"
done

# Use the original modules for all three aggregate harnesses.
set -- "$lib/system/linux.blade" "$lib/core/ct.blade" "$lib/crypto/sha256.blade" "$lib/collections/slab.blade" \
    "$lib/collections/ring.blade" "$lib/collections/sort.blade"
sweep std_test 0 "$@" "$t/std_test.blade"
sweep std_stress 8 "$@" "$lib/encoding/io.blade" "$lib/system/fd_io.blade" "$lib/crypto/hmac.blade" "$lib/crypto/chacha20.blade" "$t/std_stress.blade"
sweep std_native 0 "$@" "$t/support.blade" "$t/std.blade"
expose std/system/linux decode
expose std/crypto/sha256 K
set -- "$t/library_reference.blade" "$t/support.blade"
sweep library_controls 8 "$lib/core/ct.blade" "$lib/collections/slab.blade" "$lib/collections/ring.blade" "$lib/collections/sort.blade" \
    "$d/linux.blade" "$d/sha256.blade" "$@" "$t/library_controls.blade"
sweep library_trace 0 "$lib/core/ct.blade" "$lib/crypto/sha256.blade" "$@" "$t/library_trace.blade"
printf 'verify_sweep_cases=%d certified_images=%d gap_cases=%d tampered_images=%d\n' \
    "$((certified + gaps))" "$((2 * certified))" "$gaps" "$controls"
