#!/bin/sh
# Compare exact stdout bytes, including the newline, without host digest tools.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
bin=${1:-build}
if [ ! -x "$bin/blade_rel" ]; then ./bootstrap.sh "$bin"; fi
blade=$bin/blade_rel
d=$(mktemp -d "$bin/examples.XXXXXXXX")
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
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

set -- wc sha256sum b2sum hexdump nl
for name do
    file=examples/$name.blade
    "$blade" fmt "$file" >"$d/fmt"
    cmp "$file" "$d/fmt"
    checks=$((checks + 1))
done

# Check the exit-status clauses on the three entry points. This is
# separate from checking costs and machine code with all imports linked.
"$blade" audit --strict examples/b2sum.blade examples/hexdump.blade examples/nl.blade \
    >"$d/contracts" 2>"$d/status" || { cat "$d/status" >&2; exit 1; }
[ "$(grep -Fc 'ensures [proved] (<= result 1)' "$d/contracts")" = 3 ]
checks=$((checks + 3))

# Verify Dev and audited Release. Also run raw Release for output parity only.
for mode in --mode=dev build --mode=release; do
    cc=$blade
    if [ "$mode" = --mode=dev ]; then cc=$bin/blade1; fi
    "$cc" "$mode" --nonfunc examples/wc.blade -o "$d/wc"
    "$cc" "$mode" --nonfunc examples/sha256sum.blade src/std/sha256.blade -o "$d/sha256sum"
    "$cc" "$mode" --nonfunc examples/b2sum.blade src/std/blake2s.blade -o "$d/b2sum"
    "$cc" "$mode" --nonfunc examples/hexdump.blade src/std/io.blade -o "$d/hexdump"
    "$cc" "$mode" --nonfunc examples/nl.blade src/std/io.blade -o "$d/nl"
    for name do
        exe=$d/$name
        if [ "$mode" != --mode=release ]; then
            "$blade" verify "$exe"
            checks=$((checks + 1))
        fi
        status=0
        "$exe" <&- >"$d/out" || status=$?
        [ "$status" -eq 1 ] && [ ! -s "$d/out" ] || exit 1
        # Empty stdin produces no output from the two stream filters.
        case $name in
            hexdump|nl) printf x >"$d/input" ;;
            *) : >"$d/input" ;;
        esac
        status=0
        "$exe" <"$d/input" >&- || status=$?
        [ "$status" -eq 1 ]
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
    status=0
    "$d/b2sum" <"$d/input" >"$d/out" || status=$?
    [ "$status" = 1 ] && [ ! -s "$d/out" ] || exit 1
    checks=$((checks + 1))
done
printf 'example_checks=%s\n' "$checks"
