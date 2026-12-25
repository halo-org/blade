# Command-line examples

Build the filters from the repository root on x86-64 Linux:

```sh
./bootstrap.sh build
build/blade_rel build --nonfunc examples/wc.blade -o build/wc
build/blade_rel build --nonfunc examples/sha256sum.blade src/std/sha256.blade -o build/sha256sum
build/blade_rel build --nonfunc examples/b2sum.blade src/std/blake2s.blade -o build/b2sum
build/blade_rel build --nonfunc examples/hexdump.blade src/std/io.blade -o build/hexdump
build/blade_rel build --nonfunc examples/nl.blade src/std/io.blade -o build/nl
```

Each program reads stdin and writes stdout. It uses stack buffers, no
heap and no libc. These examples do not parse options or filenames.

```sh
printf 'one two\n' | build/wc
printf abc | build/sha256sum
printf abc | build/b2sum
printf 'abc\n' | build/hexdump
printf 'one\n\nthree' | build/nl
```

- [wc](wc.blade) prints `1 2 8` for the first input. It counts newlines,
  words and bytes. Words are runs of bytes other than ASCII whitespace
  (9 through 13 and 32). A word can span several 4 KiB reads.
- [sha256sum](sha256sum.blade) streams 64-byte blocks through
  [SHA-256 compression](../src/std/sha256.blade). It prints 64 lowercase
  hex digits and a newline.
- [b2sum](b2sum.blade) computes unkeyed **BLAKE2s-256**, not BLAKE2b.
  It uses the same output format as `sha256sum`. The [library](../src/std/blake2s.blade)
  takes the entire message in one call. Inputs over 64 KiB fail without
  printing a digest.
- [hexdump](hexdump.blade) prints `61 62 63 0a` for the fourth input. It
  separates bytes with spaces and ends each row of up to 16 bytes with
  a newline. Empty input produces no output.
- [nl](nl.blade) prefixes each line with its decimal number starting at 1
  and a tab. It numbers empty lines and preserves all input bytes. It does
  not add a missing final newline.

`wc` and `sha256sum` must reach EOF within 2³² reads. `hexdump` and `nl`
must reach EOF within 2²³ reads. These limits bound work even when reads
are short. Exceeding a limit or encountering an I/O error returns status
1. `hexdump` and `nl` use [Io](../src/std/io.blade) to retry short writes.
`wc`, `sha256sum` and `b2sum` return 1 on a short write.

`build` selects audited Release output. `--nonfunc` checks the structural
cost bounds. Run `./test/blade/check_examples.sh build` to verify Dev and
audited Release images and compare stdout with fixed test vectors. The
test runs raw Release for output comparison only.

## Portable block filters

[Adler-32](portable/adler32.blade) and the [UTF-8 validator](portable/utf8.blade)
are alternative implementations of the same Core Blade module, `Filter`.
Build **one** of them at a time. Only the host changes across targets:

```sh
src=examples/portable/adler32.blade
build/blade_rel build --nonfunc "$src" examples/portable/host.blade -o build/filter
build/blade_rel build --target=arm64 "$src" -o build/filter.arm64
build/blade_rel build --target=wasm32 "$src" -o build/filter.wasm

printf Wikipedia | build/filter | od -An -tx1
printf Wikipedia | node examples/portable/host.mjs build/filter.wasm | od -An -tx1
```

Both commands print `11 e6 03 98`, the four big-endian bytes of the checksum.
The second command needs Node.js. The ARM64 ELF runs directly on ARM64 Linux.
To run it on x86-64 Linux, translate it with the instruction simulator:

```sh
build/blade_rel --mode=dev test/arm64/sim.blade -o build/sim
build/sim build/filter.arm64 build/filter.sim --linux
printf Wikipedia | build/filter.sim | od -An -tx1
```

Each nonempty read is a separate block of at most 32 KiB. Empty stdin
produces no output. The checksum resets on every block. The validator
writes one byte per block: `01` for valid UTF-8, `00` otherwise. It rejects a
partial character at a block boundary. A pipe can produce short reads,
so these filters do not compute whole-stream results. The native host
returns 1 on I/O error, a short write or failure to reach EOF within 2²⁴ reads.

The ARM64 startup code and [Wasm host](portable/host.mjs) pass byte offsets
and a count to `run(32768, n, 65536)`. They reserve 32 KiB for input and
64 KiB for output. The [x86-64 host](portable/host.blade) passes slices of
the same sizes. Each filter returns the number of output bytes.

Run `./test/blade/check_portable.sh build` for fixed binary test vectors,
including a two-block input. It checks the buffer and result-size contracts
with `audit --strict`, verifies native Dev and audited Release images, and
compares output from both, raw Release and the simulated ARM64 ELF.
The native Wasm validator checks structure on every run. With Node.js on
`PATH`, V8 also runs the same vectors. These checks run in `./test.sh --full`.
