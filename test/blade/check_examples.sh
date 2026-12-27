#!/bin/sh
# Compare exact stdout bytes, including the newline, without host digest tools.
export CDPATH=
. "${0%/*}/unit_common.sh"
. test/blade/check_common.sh
checks=0

expect() {
    "$d/$1" <"$d/input" >"$d/out"
    cmp "$d/want" "$d/out"
    checks=$((checks + 1))
}

# Fixed SHA-256 and unkeyed BLAKE2s-256 vectors for the same byte stream.
sample() {
    printf '%s\n' "$1" >"$d/want"
    expect wc
    printf '%s\n' "$2" >"$d/want"
    expect sha256sum
    printf '%s\n' "$3" >"$d/want"
    expect b2sum
}

zeros() {
    dd if=/dev/zero bs="$1" count=1 >"$d/input" 2>/dev/null
}

set -- examples/wc.blade test/integration/cli/*.blade
for file do
    "$blade" fmt "$file" >"$d/fmt"
    cmp "$file" "$d/fmt"
    checks=$((checks + 1))
done

# Audit each alternative with its actual providers. Strict reports imported
# obligations too. Fail on any unproved export outside of these dependencies,
# and require both the application and the forwarding entry to prove status.
app() {
    name=${1##*/}; name=${name%.blade}
    case $name in
        wc) ;;
        sha256sum) set -- "$1" src/std/crypto/sha256.blade ;;
        b2sum) set -- "$1" src/std/crypto/blake2s.blade ;;
        fizzbuzz|nl) set -- "$1" src/std/encoding/io.blade src/std/entry/stream.blade ;;
        hexdump) set -- "$1" src/std/entry/stream.blade ;;
        *) fail "unknown application: $1" ;;
    esac
    set -- "$@" src/std/system/host.blade src/std/entry/host_linux.blade
    if [ "$mode" != audit ]; then
        rm -f "$d/$name"
        "$cc" "$mode" --nonfunc "$@" -o "$d/$name"
        return
    fi
    rc=0
    "$cc" audit --strict "$@" >"$d/contracts" 2>"$d/status" || rc=$?
    case $rc in 0|6) ;; *) cat "$d/status" >&2; exit 1 ;; esac
    # Exit 6 is legitimate only when the audit reports unproved exports.
    exported=no app_proved=0 main_proved=0 summary=
    while IFS= read -r line || [ -n "$line" ]; do
        case $line in
            'proved_clauses='*)
                [ -z "$summary" ] || fail "duplicate audit summary for $name"
                IFS='= ' read -r key p key u key e key b <<EOF
$line
EOF
                for n in "$p" "$u" "$e" "$b"; do
                    case $n in ''|*[!0-9]*|0?*) fail "bad audit count for $name: $line" ;; esac
                done
                [ "$line" = "proved_clauses=$p unproved_clauses=$u unproved_export_clauses=$e unproved_bounds=$b" ] ||
                    fail "bad audit summary for $name: $line"
                if [ "$e" = 0 ]; then summary=0; else summary=6; fi ;;
            'private '*) exported=no ;;
            'export fn App.app') exported=app ;;
            'export fn LinuxHost.main') exported=main ;;
            'export fn Blake2s.'*|'export fn Io.'*|'export fn Sha256.'*|'export fn Stream.'*)
                exported=dependency ;;
            'export '*) fail "unexpected export: $line" ;;
            '  ensures [proved] (<= result 1)')
                case $exported in
                    app) app_proved=$((app_proved+1)) ;;
                    main) main_proved=$((main_proved+1)) ;;
                esac ;;
            '  bounds '*) ;;
            *'[unproved]'*) case $exported in app|main) fail "$line" ;; esac ;;
        esac
    done <"$d/contracts"
    [ "$rc" = "$summary" ] || fail "inconsistent strict audit for $name (exit $rc)"
    [ "$app_proved" = 1 ] || fail "unproved app status in $name"
    [ "$main_proved" = 1 ] || fail "unproved main status in $name"
}
mode=audit
for cc in "$bin/blade1" "$blade"; do
    for file in "$@" examples/fizzbuzz.blade; do
        app "$file"
        checks=$((checks + 1))
    done
done

# Verify Dev and audited Release. Also run raw Release for output parity only.
for mode in --mode=dev build --mode=release; do
    cc=$blade
    if [ "$mode" = --mode=dev ]; then cc=$bin/blade1; fi
    for file do
        app "$file"
        exe=$d/$name
        if [ "$mode" != --mode=release ]; then
            "$blade" verify "$exe"
            checks=$((checks + 1))
        fi
        status 1 "$exe" <&- >"$d/out"
        [ ! -s "$d/out" ] || fail "$name: output on closed stdin"
        # Empty stdin produces no output from the two stream filters.
        case $name in
            hexdump|nl) printf x >"$d/input" ;;
            *) : >"$d/input" ;;
        esac
        status 1 "$exe" <"$d/input" >&-
        checks=$((checks + 2))
    done

    : >"$d/input"
    sample '0 0 0' e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855 \
        69217a3079908094e11121d042354a7c1f55b6482ca1a51e1b250dfd1ed0eef9
    : >"$d/want"
    expect nl
    expect hexdump

    printf abc >"$d/input"
    sample '0 1 3' ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad \
        508c5e8c327c14e2e1a72ba34eeb452f37458b209ed63a294d999b4c86675982
    printf 'hello world\n\n two\tthree four\n' >"$d/input"
    sample '3 5 29' 9dd73d6e8054a320b2c45e9bab22e658c485ee7c5616e0687f4de0ccf2e3468f \
        aebcc2e0443d641cbfffc3b1b2ce63aaf43e9cfb80520d464bb5b11f6de7cb0b
    printf '\000\377\t\v\f\r\nZ' >"$d/input"
    sample '1 2 8' e8704be99444c4ceff53ae8c7fc11d0cd572a24496408b6df8245ac5f78a3647 \
        754a5cecd22f0539457becd2c643ed203acb8a15a82b2fb9c435d2305e3416e7
    printf '1\t\000\377\t\v\f\r\n2\tZ' >"$d/want"
    expect nl
    printf '00 ff 09 0b 0c 0d 0a 5a\n' >"$d/want"
    expect hexdump
    for i in 1 2 3 4 5 6 7 8 9 10 11 12; do printf 'hello blade\n'; done >"$d/input"
    sample '12 24 144' 324062ac993975121fc15436951f20089c5a9d92d8f7f5114f7c733bca6b8369 \
        46bf96dc7237620b22f05d12f304c4a8cbaecbbd7c8d3e10beb2cd8b83989d3a

    # Padding boundary, full block and partial block after compression.
    zeros 55
    sample '0 1 55' 02779466cdec163811d078815c633f21901413081449002f24aa3e80f0b88ef7 \
        ef90fc0f87eefcb19db2c62cafc318efa19a08288fa32c34b2d81585b4daf30d
    zeros 56
    sample '0 1 56' d4817aa5497628e7c77e6b606107042bbba3130888c5f47a375e6179be789fbb \
        1481ffc79bb06b35aa032d80ec384dc8cd38f03fb7f298441f85a30fd11ab67d
    zeros 63
    sample '0 1 63' c7723fa1e0127975e49e62e753db53924c1bd84b8ac1ac08df78d09270f3d971 \
        d962856f3fcfaac80a84722012c38da68cce6b924a397d5a3db009babefdee61
    zeros 64
    sample '0 1 64' f5a5fd42d16a20302798ef6ed309979b43003d2320d9f0e8ea9831a92759fb4b \
        ae09db7cd54f42b490ef09b6bc541af688e4959bb8c53f359a6f56e38ab454a3
    zeros 65
    sample '0 1 65' 98ce42deef51d40269d542f5314bef2c7468d401ad5d85168bfab4c0108f75f7 \
        857328bf990b00922782d3e81c6054c25d3375d386c7424abe3e01d79041046c

    # One word crosses wc's buffer boundary. A short final read follows.
    zeros 4097
    printf ' end\n' >>"$d/input"
    sample '1 2 4102' d0cce279e8ee7a014fcff47c855c8089de8a419ece5c7d62ac5fc509bc7f146d \
        4cfd56df6aeea001c98e5ebbebe6cca926c344b045df063f85654a48bb7f1394
    { printf '1\t'; cat "$d/input"; } >"$d/want"
    expect nl
    row='00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00'
    {
        i=0
        while [ "$i" -lt 256 ]; do
            printf '%s\n' "$row"
            i=$((i + 1))
        done
        printf '00 20 65 6e 64 0a\n'
    } >"$d/want"
    expect hexdump
    zeros 16
    printf '%s\n' "$row" >"$d/want"
    expect hexdump

    # A second full block needs a leading separator. The output now fills
    # the shared buffer up to and including the last input byte.
    i=0
    while [ "$i" -lt 512 ]; do
        printf '0123456789abcdef'
        printf '30 31 32 33 34 35 36 37 38 39 61 62 63 64 65 66\n' >&3
        i=$((i + 1))
    done >"$d/input" 3>"$d/want"
    expect hexdump

    # Cross decimal widths and a read boundary with consecutive newlines.
    i=1
    while [ "$i" -le 1025 ]; do
        printf '\n'
        printf '%s\t\n' "$i" >&3
        i=$((i + 1))
    done >"$d/input" 3>"$d/want"
    expect nl

    # Exact capacity is valid. One more byte must not yield a prefix digest.
    zeros 65536
    printf '6803017426bf90e3be35b660779bf2e17b183a761d5fb34ef5d8371b9918d1ab\n' >"$d/want"
    expect b2sum
    printf x >>"$d/input"
    status 1 "$d/b2sum" <"$d/input" >"$d/out"
    [ ! -s "$d/out" ] || fail 'oversized input produced a prefix digest'
    checks=$((checks + 1))
done

# Invert exactly one (u64 (== ...)) in a named function body. Both images
# must verify and exit normally; a crash or a bad build is not a detection.
checked_run() {
    fresh_build "$d/candidate" "$blade" build --nonfunc "$@"
    "$blade" verify "$d/candidate"
    "$d/candidate" <"$d/input" >"$d/out"
}

mutation() {
    fn=$1 source=$2 expected=$3 wrong=$4; shift 4
    "$d/invert" "$fn" <"$source" >"$d/mutant.blade" ||
        fail "$source:$fn: expected one equality cast to u64"
    printf '%s\n' "$expected" >"$d/want"
    checked_run "$source" "$@"
    cmp "$d/want" "$d/out" || fail "$source:$fn: original failed oracle"
    checked_run "$d/mutant.blade" "$@"
    expect_miss "$source:$fn: == to != survived" cmp -s "$d/want" "$d/out"
    printf '%s\n' "$wrong" >"$d/want"
    cmp "$d/want" "$d/out" || fail "$source:$fn: unexpected mutant output"
    checks=$((checks + 3))
}

fresh_build "$d/invert" "$blade" build --nonfunc test/mutation/invert.blade \
    src/lex.blade src/parse.blade src/std/encoding/bytes.blade
"$blade" verify "$d/invert"
printf 'x\nxy' >"$d/input"
mutation count examples/wc.blade '1 2 4' '3 2 4' src/std/system/host.blade src/std/entry/host_linux.blade
mutation count-byte src/std/encoding/bytes.blade 1 3 test/mutation/lines.blade

# The client exercises every transition through saturation. Reject both an
# invalid transition inside the owner and a direct field read outside it.
client=examples/meter/main.blade
meter=examples/meter/meter.blade
fresh_build "$d/meter" "$blade" build --nonfunc "$client" "$meter"
"$d/meter"
cc=$blade mode=build controls=0
check_limits "$meter" "$client" "$meter"
check_limits "$client" "$client" "$meter"
change '(+ meter.ticks 1)' '(+ meter.ticks 2)' <"$meter" >"$d/invalid"
status 6 "$blade" build --nonfunc "$client" "$d/invalid" -o "$d/rejected" 2>"$d/log"
grep -Fq 'struct invariant tick' "$d/log"
no_output "$d/rejected"
change '(value (ref meter)) 100' 'meter.ticks 100' <"$client" >"$d/leak"
status 23 "$blade" build --nonfunc "$d/leak" "$meter" -o "$d/rejected" 2>"$d/log"
grep -Fq 'private record representation' "$d/log"
no_output "$d/rejected"
checks=$((checks + 3 + controls))
printf 'example_checks=%s\n' "$checks"
