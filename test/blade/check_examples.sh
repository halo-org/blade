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

sample() {
    "$d/wc" <"$d/input" >"$d/out"
    printf '%s\n' "$1" | cmp - "$d/out"
    "$d/sha256sum" <"$d/input" >"$d/out"
    printf '%s\n' "$2" | cmp - "$d/out"
    checks=$((checks + 2))
}

zeros() {
    dd if=/dev/zero bs="$1" count=1 >"$d/input" 2>/dev/null
}

for file in examples/wc.blade examples/sha256sum.blade; do
    "$blade" fmt "$file" >"$d/fmt"
    cmp "$file" "$d/fmt"
    checks=$((checks + 1))
done

# Verify Dev and audited Release. Also run raw Release for output parity only.
# Sha256.digest-prefixed has dynamic loop bounds outside --nonfunc.
for mode in --mode=dev build --mode=release; do
    cc=$blade
    if [ "$mode" = --mode=dev ]; then cc=$bin/blade1; fi
    "$cc" "$mode" --nonfunc examples/wc.blade -o "$d/wc"
    "$cc" "$mode" examples/sha256sum.blade src/std/sha256.blade -o "$d/sha256sum"
    for exe in "$d/wc" "$d/sha256sum"; do
        if [ "$mode" != --mode=release ]; then
            "$blade" verify "$exe"
            checks=$((checks + 1))
        fi
        status=0
        "$exe" <&- >"$d/out" || status=$?
        [ "$status" -eq 1 ] && [ ! -s "$d/out" ] || exit 1
        status=0
        "$exe" </dev/null >&- || status=$?
        [ "$status" -eq 1 ]
        checks=$((checks + 2))
    done

    : >"$d/input"
    sample '0 0 0' e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855
    printf abc >"$d/input"
    sample '0 1 3' ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad
    printf 'hello world\n\n two\tthree four\n' >"$d/input"
    sample '3 5 29' 9dd73d6e8054a320b2c45e9bab22e658c485ee7c5616e0687f4de0ccf2e3468f
    printf '\000\377\t\v\f\r\nZ' >"$d/input"
    sample '1 2 8' e8704be99444c4ceff53ae8c7fc11d0cd572a24496408b6df8245ac5f78a3647
    for i in 1 2 3 4 5 6 7 8 9 10 11 12; do printf 'hello blade\n'; done >"$d/input"
    sample '12 24 144' 324062ac993975121fc15436951f20089c5a9d92d8f7f5114f7c733bca6b8369

    # Padding boundary, full block and partial block after compression.
    zeros 55
    sample '0 1 55' 02779466cdec163811d078815c633f21901413081449002f24aa3e80f0b88ef7
    zeros 56
    sample '0 1 56' d4817aa5497628e7c77e6b606107042bbba3130888c5f47a375e6179be789fbb
    zeros 63
    sample '0 1 63' c7723fa1e0127975e49e62e753db53924c1bd84b8ac1ac08df78d09270f3d971
    zeros 64
    sample '0 1 64' f5a5fd42d16a20302798ef6ed309979b43003d2320d9f0e8ea9831a92759fb4b
    zeros 65
    sample '0 1 65' 98ce42deef51d40269d542f5314bef2c7468d401ad5d85168bfab4c0108f75f7

    # One word crosses wc's buffer boundary. A short final read follows.
    zeros 4097
    printf ' end\n' >>"$d/input"
    sample '1 2 4102' d0cce279e8ee7a014fcff47c855c8089de8a419ece5c7d62ac5fc509bc7f146d
done
printf 'example_checks=%s\n' "$checks"
