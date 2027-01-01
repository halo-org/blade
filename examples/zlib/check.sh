#!/bin/sh
# Use system libz only in the test harness, not in the Blade executable.
set -efu
case $0 in */*) base=${0%/*} ;; *) base=. ;; esac
. "$base/../../test/blade/check_common.sh"
check_root
[ "$#" -le 1 ] || { echo "usage: $0 [BUILD]" >&2; exit 1; }
bin=${1:-build}
case $bin in -*) bin=./$bin ;; esac
[ -d build ] || mkdir -p build
check_workspace build/zlib.XXXXXXXX
umask 077
core=examples/zlib/codec.blade
src=examples/zlib/adapters
set -- "$core" "$src/spec_ref.blade" "$src/simple_codec.blade" "$src/fast_codec.blade"
"$bin/blade" prove --cache="$d" "$core"
"$bin/blade" test --nonfunc "$@" test/blade/prover/test_prove_zlib.blade
set -- "$@" "$src/main.blade"
"$bin/blade" test --nonfunc "$@" -o "$d/raw"
"$bin/blade" verify "$d/raw"
"$bin/blade" cost "$@" > "$d/cost"

# The entire specification and proof section must erase from the executable.
{
    while IFS= read -r line; do
        case $line in '  (ghost-enum '*) break ;; esac
        printf '%s\n' "$line"
    done <"$core"
    printf ')\n'
} >"$d/erased.blade"
shift
"$bin/blade" test --nonfunc "$d/erased.blade" "$@" -o "$d/erased"
cmp "$d/raw" "$d/erased"

"${CC:-cc}" -O3 bench/ref_c/zlib_ref.c -lz -o "$d/zlib_ref"
"$d/zlib_ref" --dump "$d" > "$d/reference.json"
python3 examples/zlib/check.py "$d" "$bin/blade"

# Keep the randomized checks outside the timed runs.
python3 -B - "$d/raw" <<'PY'
import random
import sys
import zlib

sys.path.insert(0, 'examples/zlib')
from check import MIB, malformed, require, run

binary = sys.argv[1]
rng = random.Random(1951)
strategies = (zlib.Z_DEFAULT_STRATEGY, zlib.Z_FIXED, zlib.Z_RLE,
              zlib.Z_HUFFMAN_ONLY, zlib.Z_FILTERED)


def random_bytes(n):
    return rng.getrandbits(n * 8).to_bytes(n, 'little')


for case in range(512):
    size = rng.randrange(16385)
    if case % 3 == 0:
        unit = random_bytes(rng.randrange(1, 260))
        raw = (unit * (size // len(unit) + 1))[:size]
    elif case % 3 == 1:
        alphabet = random_bytes(rng.randrange(2, 64))
        raw = bytes(rng.choices(alphabet, k=size))
    else:
        raw = random_bytes(size)
    encoder = zlib.compressobj(rng.randrange(10), zlib.DEFLATED, -15, 8,
                               rng.choice(strategies))
    cut = rng.randrange(size + 1)
    stream = encoder.compress(raw[:cut])
    if case % 2:
        stream += encoder.flush(zlib.Z_SYNC_FLUSH)
    stream += encoder.compress(raw[cut:]) + encoder.flush()
    require(run(binary, 'inflate-fast', stream) == raw, f'inflate case {case}')
    run(binary, 'inflate-fast', stream[:-1], 3)

    coded = run(binary, 'deflate-fast', raw)
    decoder = zlib.decompressobj(-15)
    require(decoder.decompress(coded) == raw and decoder.eof and not decoder.unused_data,
            f'deflate case {case}')
    require(len(coded) <= size + 5, f'stored limit case {case}')
    require(run(binary, 'inflate-fast', coded) == raw, f'round trip case {case}')

# Exercise reserved symbols with enough lookahead for the full-word path.
for bad in malformed():
    padded = bad + bytes(8)
    try:
        zlib.decompress(padded, -15)
    except zlib.error:
        run(binary, 'inflate-fast', padded, 3)

# Once output fills, keep validating the remaining blocks before returning NoSpace.
encoder = zlib.compressobj(6, zlib.DEFLATED, -15)
prefix = encoder.compress(bytes(2 * MIB + 1)) + encoder.flush(zlib.Z_SYNC_FLUSH)
run(binary, 'inflate-fast', prefix + encoder.flush(), 1)
run(binary, 'inflate-fast', prefix + bytes([7]), 3)
print('512 seeded bidirectional streams, truncations and malformed guards passed.')
PY
