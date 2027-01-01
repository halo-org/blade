# Raw DEFLATE

The codecs read or write one RFC 1951 stream. There is no zlib or gzip
wrapper, checksum or preset dictionary. To build, run the self-tests and
pipe a stream between two implementations:

```sh
./bootstrap.sh build
build/blade prove examples/zlib/*.blade
build/blade test --nonfunc examples/zlib/*.blade examples/zlib/adapters/*.blade -o build/raw
build/blade verify build/raw
printf 'red green red green\n' | build/raw deflate-fast | build/raw inflate-reference
```

Run `build/raw` without arguments to repeat the self-tests. Filters read
standard input and write standard output. Use `deflate-stored`,
`deflate-fixed`, `deflate` or `deflate-fast` to encode. Use `inflate-reference`,
`inflate` or `inflate-fast` to decode. The unqualified commands select the
simple codecs.

## Interface

Pass disjoint input and output slices to the Blade functions. On success,
`RawResult.size` counts the bytes written. Only that prefix is defined.
On failure the size is zero and the output is unspecified. The filter exits
with the numeric status and writes no output on codec errors.

| Status | Meaning |
| --- | --- |
| 0 Ok | Complete stream |
| 1 NoSpace | Destination too small |
| 2 TooLarge | Input exceeds 1 MiB for deflate or 2 MiB for inflate |
| 3 Malformed | Invalid or truncated stream, or trailing bytes |

Unused bits in the last byte are allowed. Inflate continues validating
symbols and distances after it runs out of space so that malformed input
still returns Malformed. For `n` input bytes within the limit,
`encoded-limit(n)` gives enough space for stored, simple and fast deflate.
Fixed-only output can be larger. Only the command-line driver maps I/O
buffers, with room for 2 MiB of output. The codecs and self-tests use no
heap.

## How the codecs fit together

- `RawSpec` reads bits one at a time. All decoders use its block headers,
  canonical Huffman trees and forward copies for overlapping matches.
- `SimpleCodec` peeks at up to four bytes to decode one symbol. Its fixed
  encoder uses distance-one matches. Both fixed encoders go through
  `emit-token`, which checks the length, distance and every byte of a
  proposed match against the input before writing bits.
- `FastCodec` searches a bounded hash chain in the previous 32 KiB and
  tries a one-byte delay for short matches. It can choose stored blocks
  instead of a fixed block. Its decoder uses a 10-bit literal/length table
  and an 8-bit distance table. Short literal pairs share an entry. Longer
  codes fall back to the simple decoder. Lookahead can extend past the end
  with zero bits, but consumption cannot.

## What the proof covers

Run `build/blade prove examples/zlib/*.blade` to check `codec.blade`. To
replay certificates, create an empty directory and add `--cache=DIR` after
`prove`. The kernel checks six executable helpers and the following model
of stored data, literals and LZ77 matches:

- `Source` records input bytes and proposed matches. `encode` discards
  the matched bytes, keeping only a distance and a count. `valid` requires
  an in-range match and checks each proposed byte against the growing
  prefix. It does not assume that decoding the stream recovers the input.
- `ref-decode` reconstructs bytes over `Seq u8`. A back-reference reads
  at `len(prefix) - distance` **after each append**. For example, with
  prefix `ABC`, distance 3 and length 6, the result is `ABCABCABC`.
  `replay-run` proves this forward copy agrees with the proposed bytes
  by induction on the run, including when the copy overlaps itself.
- `token-round-trip` proves that for any valid plan `s`,
  `ref-decode(encode(s)) == bytes-of(s)`. The stored case also has a
  theorem for arbitrary input bytes, without a match premise.
- `grouped-decode` proves that processing single literals, literal pairs
  and back-references in groups gives the same bytes as decoding the
  flattened token stream. `fast-round-trip` applies this to any grouping
  of the encoded tokens for a valid plan.

The executable helpers check match ranges, scan candidate matches, write
stored lengths and pack lookup fields. For instance, the range predicate
used by the emitter also appears in the model. The prefix scan proof
bounds its result and checks a mismatch at any early stop; it does not
prove that all preceding bytes matched.

The byte-stream implementations in `adapters/` use the shared `Deflate`
and `Inflate` contracts exported by `RawSpec` for capacity and status
conditions. These are **not** end-to-end kernel proofs of RFC 1951. The
connection from input bytes to a valid plan and from packed bits to the
right tokens, including Huffman parsing, table construction, error handling
and I/O, is tested rather than proved. `--nonfunc` checks resource bounds;
`verify` checks the executable, not that connection.

## Differential checks and throughput

Run `examples/zlib/check.sh` from the repository root. The harness needs a
C compiler, zlib headers and library, and Python 3 with zlib support. The
Blade executable does not link to libz.

The script rejects twelve proof mutations with a populated cache, checks
heap budgets and compares the executable byte for byte with a build that
omits all ghost declarations. It tests 512 seeded streams and malformed
inputs, then compares bytes in both directions on the nine corpora
from `bench/ref_c/zlib_ref.c --dump`. These are functional tests, not proofs
of round-trip correctness. The throughput table reports median decimal MB/s
for five timed batches of 1 MiB of uncompressed data. Both decoders in the
table read the same libz streams. File and pipe I/O are outside the timings.
