#!/bin/sh
set -eu
tool=$(realpath "$1")
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
cd "$dir"

# Exercise register pressure, writes, read-only kernels and every width.
for n in 6 32 1024; do
    "$tool" generate "$n" bank expected
    test "$(wc -l < bank)" -eq $((n*25))
    "$tool" format bank | cmp bank -
    "$tool" parity bank
    "$tool" build bank summary >/dev/null
    "$tool" build bank expanded baseline >/dev/null
    cmp summary expanded
    for parser in scalar sse2 avx2; do
        "$tool" build bank fixed "$parser" >/dev/null
        cmp fixed expanded
    done
    if test "$n" = 6; then
        # Shift every atom across both 32- and 64-byte block boundaries.
        width=0
        while test "$width" -lt 64; do
            (printf '%*s' "$width" ''; cat bank) > shifted
            "$tool" parity shifted
            width=$((width+1))
        done
    fi
    ./summary > actual
    cmp expected actual
done

# Whitespace between an opening parenthesis and head selects scalar fallback.
sed 's/(fn /( fn /g' bank > spaced
"$tool" build spaced fallback >/dev/null
cmp fallback expanded
for parser in sse2 avx2; do
    status=0
    "$tool" build spaced strict "$parser" >log 2>&1 || status=$?
    test "$status" = 2 && test ! -e strict || exit 1
done

# Names, dimensions, arithmetic and array indices come from the source.
# Replacing the reduction term with 1 must return precisely each trip count.
sed -e 's/samples/values/g' -e 's/Control/Params/g' -e 's/(+ sum pixel)/(+ sum 1)/g' bank > counts
"$tool" build counts executable >/dev/null
./executable > actual
od -An -v -tu4 actual | awk '{for(i=1;i<=NF;i++)print $i}' > words
awk '$1=="(for" {print $4}' bank | cmp words -

reject() {
    phase=$1
    sed "$2" bank > bad
    if cmp -s bad bank; then echo "no change: $2" >&2; exit 1; fi
    for mode in auto baseline scalar sse2 avx2; do
        code=0
        "$tool" build bad rejected $mode >log 2>&1 || code=$?
        if test "$code" != "$phase" || test -e rejected; then
            cat log; echo "expected phase $phase for $2; got $code" >&2; exit 1
        fi
    done
}
reject 2 '1s/(module/(mod/'
reject 2 's/(at samples i)/(at samples)/'
reject 3 's/channel00001/channel00000/'
reject 3 's/(offset u32 4)/(offset u32 0)/'
reject 3 's/(array u32/(array u64/'
reject 3 's/(ref Control)/(ref Missing)/'
reject 3 's/(let lane/(let raw/'
reject 3 's/(let raw (at samples i))/(let raw cfg)/'
reject 3 's/(read cfg)/(write cfg)/'
reject 3 's/(write samples)/(read samples)/'
reject 3 's/(put samples/(put cfg/'
reject 3 's/(field cfg gain)/(field cfg missing)/'
reject 3 's/(let raw (at samples i))/(let raw sum)/'
reject 3 's/(set! sum/(set! pixel/'
reject 3 's/(return sum)/(return i)/'
reject 3 's/(stack 128)/(stack 4294967296)/'
reject 4 's/(stack 128)/(stack 1)/'
reject 4 's/(steps 8192)/(steps 4)/'
reject 4 's/(field cfg gain) 63/(field cfg gain) 6/'
reject 4 's/(<= result [0-9]*)/(<= result 0)/'
reject 4 's/(<= i [0-9]*)/(<= i 0)/'
reject 4 's/(decreases (- [0-9]*/(decreases (- 0/'
reject 4 's/(at samples i)/(at samples (+ i 1))/'
reject 4 's/(put samples i/(put samples 128/'
reject 4 's/(+ product bias)/(* product 4294967295)/'
reject 4 's/(+ shifted phase)/(+ shifted 4294967295)/'
reject 4 's/(var sum u32 0)/(var sum u32 4294967295)/'
echo 'PASS: canonical S1, oracle, native output, proof gate and rejection phases'
