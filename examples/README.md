# Blade examples

Run [the bootstrap](../README.md#build-and-run) from the repository root on
x86-64 Linux. For a first program, try [FizzBuzz](fizzbuzz.blade).

## Command-line filters

These filters use stdin, stdout and stack buffers. They parse no options or
filenames. `--nonfunc` adds [resource checks](../docs/architecture.md#resource-checks).

```sh
build/blade_rel build --nonfunc examples/wc.blade -o build/wc
build/blade_rel build --nonfunc examples/sha256sum.blade src/std/sha256.blade -o build/sha256sum
build/blade_rel build --nonfunc examples/b2sum.blade src/std/blake2s.blade -o build/b2sum
build/blade_rel build --nonfunc examples/hexdump.blade src/std/io.blade -o build/hexdump
build/blade_rel build --nonfunc examples/nl.blade src/std/io.blade -o build/nl

printf 'one two\n' | build/wc
printf 'abc\n' | build/hexdump
```

| Filter | Output |
| --- | --- |
| [wc](wc.blade) | Newlines, words and bytes (`1 2 8` above). ASCII bytes 9–13 and 32 separate words. |
| [hexdump](hexdump.blade) | Up to 16 bytes per row (`61 62 63 0a` above). |
| [nl](nl.blade) | Line number from 1, tab and original line. Includes empty lines. No added final newline. |
| [sha256sum](sha256sum.blade) | Streaming SHA-256 in lowercase hex. |
| [b2sum](b2sum.blade) | Unkeyed BLAKE2s-256 in lowercase hex. No digest over 64 KiB of input. |

`wc` and `sha256sum` must reach EOF within 2³² reads, `hexdump` and `nl`
within 2²³. Exceeding a limit or encountering an I/O error returns 1.
Only `hexdump` and `nl` retry short writes. Run
`./test/blade/check_examples.sh build` to compare exact output bytes.

## Portable block filters

[Adler-32](portable/adler32.blade) and [UTF-8](portable/utf8.blade) both
define `Filter.run`. Compile one at a time. Only the host changes.

```sh
src=examples/portable/adler32.blade
build/blade_rel build --nonfunc "$src" examples/portable/host.blade -o build/filter
build/blade_rel build --target=arm64 "$src" -o build/filter.arm64
build/blade_rel build --target=wasm32 "$src" -o build/filter.wasm

printf Wikipedia | build/filter | od -An -tx1
printf Wikipedia | node examples/portable/host.mjs build/filter.wasm | od -An -tx1
```

Both print `11 e6 03 98`, the big-endian checksum. The [Wasm host](portable/host.mjs)
needs Node.js. Run `build/filter.arm64` on ARM64 Linux or translate it on x86-64:

```sh
build/blade_rel --mode=dev test/arm64/sim.blade -o build/sim
build/sim build/filter.arm64 build/filter.sim --linux >/dev/null
printf Wikipedia | build/filter.sim | od -An -tx1
```

Each nonempty read starts a new block of at most 32 KiB and resets the
checksum. The UTF-8 filter writes one byte per block (`01` valid, `00` invalid).
A short read can split a character and invalidate both blocks. The
[x86-64 host](portable/host.blade) returns 1 on I/O error, a short write or
failure to reach EOF within 2²⁴ reads. Run `./test/blade/check_portable.sh build`
for [cross-target tests](../test/blade/check_portable.sh).

## Replay a protocol without I/O

[Rpc.tick](sans_io/rpc.blade) takes one event and returns the next state and
an action. [Replay](sans_io/replay.blade) checks the echo for payloads of 1
to 63 bytes across partial reads and writes. Success is silent.

```sh
build/blade_rel build --nonfunc examples/sans_io/*.blade -o build/rpc
build/rpc
build/blade_rel audit examples/sans_io/*.blade
```

Both modules declare `(pure)`. Supply all providers to `check`, `audit` and
native builds. The [sans-I/O check](../docs/architecture.md#sans-io) starts
at every function in a marked module, including private helpers, and follows
calls into providers.

## Render a staged HTML template

The [Hiccup template compiler](html_template/README.md) turns
[page.html.sexp](html_template/page.html.sexp) into a [pure Blade renderer](html_template/page.blade).
Build the checked-in renderer with [Html](../src/std/html.blade) and the
[demo](html_template/page_demo.blade). No template parser runs at startup.

```sh
ex=examples/html_template
build/blade_rel build --nonfunc --invariants src/std/html.blade \
    "$ex/page.blade" "$ex/page_demo.blade" -o build/page
build/page
```

Look for `&lt;Hello&gt;` in the heading. The demo passes `<Hello>` as text.

## Inspect a Multiboot2 guest

[MetalImage](unikernel/image.blade) is a `(pure)` module. `build-image` takes
a zeroed 24,576-byte buffer. `inspect-image` checks the headers, code,
padding, page tables and descriptor tables. [Metal](unikernel/metal.blade)
handles Linux I/O and declares the host and hardware assumptions.

```sh
./examples/unikernel/check.sh build
build/metal build/metal.elf
```

The script deliberately lowers a stack bound, so expect one E008 diagnostic.
It runs `build/metal` without arguments to write the guest to
`build/metal.elf`. Passing a path checks that file instead. Success is
silent. Neither command boots the guest. Do not run the guest on the host.
