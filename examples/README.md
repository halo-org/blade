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
