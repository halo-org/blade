# Blade examples

Run the blocks in order from the repository root on [x86-64 Linux](../README.md#build-and-run).
Use one POSIX shell to reuse the `linux_app` function.

## Command-line filters

Link one `App` with [Host](../src/std/host.blade), which declares `Console`.
[LinuxHost](../src/std/entry/host_linux.blade) supplies `main` and calls
`App.app` with `Console` bound to stdin, stdout and stderr. `linux_app` saves
a report beside each executable and adds [resource checks](../docs/architecture.md#resource-checks).

```sh
./bootstrap.sh build
linux_app() (
    dest=build/$1; shift
    build/blade_rel audit --status "$@" src/std/host.blade \
        src/std/entry/host_linux.blade >"$dest.audit" &&
    build/blade_rel build --nonfunc "$@" src/std/host.blade \
        src/std/entry/host_linux.blade -o "$dest"
)
stream=src/std/entry/stream.blade
linux_app fizzbuzz examples/fizzbuzz.blade src/std/io.blade "$stream"
linux_app wc examples/wc.blade
linux_app nl examples/nl.blade src/std/io.blade "$stream"
linux_app hexdump examples/hexdump.blade "$stream"
linux_app sha256sum examples/sha256sum.blade src/std/sha256.blade
linux_app b2sum examples/b2sum.blade src/std/blake2s.blade

printf 'one two\n' | build/wc
printf 'abc\n' | build/hexdump
./test/blade/check_examples.sh build
```

| Program | Output |
| --- | --- |
| [fizzbuzz](fizzbuzz.blade) | 100 lines starting with `1`, `2`, `Fizz`. |
| [wc](wc.blade) | Newlines, words and bytes (`1 2 8` above). ASCII bytes 9–13 and 32 separate words. |
| [nl](nl.blade) | Line number from 1, tab and original line. Includes empty lines. No added final newline. |
| [hexdump](hexdump.blade) | Up to 16 bytes per row (`61 62 63 0a` above). |
| [sha256sum](sha256sum.blade) | Streaming SHA-256 in lowercase hex. |
| [b2sum](b2sum.blade) | Unkeyed BLAKE2s-256 in lowercase hex. Rejects input over 64 KiB. |

`wc` and `sha256sum` must reach EOF within 2³² reads, `hexdump` and `nl`
within 2²³. I/O errors and exceeded limits return 1. Only the programs
using [Stream](../src/std/entry/stream.blade) retry short writes.

## Replay with an in-memory console

Replace `LinuxHost` with [Replay](../src/std/entry/host_mem.blade). It exports
`replay`, not `main`. Audit the same `wc` and run the [host tests](../test/blade/check_host.sh):

```sh
build/blade_rel audit examples/wc.blade src/std/host.blade \
    src/std/host_data.blade src/std/host_mem.blade src/std/entry/host_mem.blade
./test/blade/check_host.sh build
```

Find `App.app` on the `pure Replay` line. Each trial calls `(replay (ref m))`
with fresh [MemHost](../src/std/host_mem.blade) state and disjoint buffers.
The tests vary `chunk` and `faults` to reproduce short transfers and failures.

## Portable block filters

Only x86-64 builds add the [App](portable/host.blade) and `LinuxHost`.
ARM64 and Wasm take just [Adler-32](portable/adler32.blade) or [UTF-8](portable/utf8.blade).

```sh
for name in adler32 utf8; do
    src=examples/portable/$name.blade
    linux_app "$name" "$src" examples/portable/host.blade
    build/blade_rel build --target=arm64 "$src" -o "build/$name.arm64"
    build/blade_rel build --target=wasm32 "$src" -o "build/$name.wasm"
done
printf Wikipedia | build/adler32 | build/hexdump
printf Wikipedia | build/utf8 | build/hexdump
./test/blade/check_portable.sh build
```

Expect `11 e6 03 98` (big-endian checksum) and `01` (valid UTF-8). Each read
starts a block of up to 32 KiB. A split character can invalidate both (`00`).
I/O errors, short writes and no EOF within 2²⁴ reads return 1 on x86-64.
The [tests](../test/blade/check_portable.sh) translate ARM64 and validate Wasm.
With Node.js installed, they also run the [Wasm host](portable/host.mjs).

## Replay a protocol without I/O

A separate [Replay](sans_io/replay.blade) tests [Rpc.tick](sans_io/rpc.blade)
with partial reads and writes for payloads of 1 to 63 bytes. Success is silent.

```sh
build/blade_rel build --nonfunc examples/sans_io/*.blade -o build/rpc
build/rpc
build/blade_rel audit examples/sans_io/*.blade
```

Both modules declare `(pure)`. Supply all providers to `check`, `audit` and
native builds. The [purity check](../docs/architecture.md#sans-io) follows calls across modules.

## Render a staged HTML template

The [Hiccup template compiler](html_template/README.md) turns
[page.html.sexp](html_template/page.html.sexp) into a [pure Blade renderer](html_template/page.blade).
The [demo](html_template/page_demo.blade) needs [Html](../src/std/html.blade), not a parser.

```sh
ex=examples/html_template
build/blade_rel build --nonfunc --invariants src/std/html.blade \
    "$ex/page.blade" "$ex/page_demo.blade" -o build/page
build/page
```

Look for `&lt;Hello&gt;` in the heading. The demo passes `<Hello>` as text.

## Inspect a Multiboot2 guest

The `(pure)` module [MetalImage](unikernel/image.blade) builds and inspects
an image in a zeroed 24,576-byte buffer. [Metal](unikernel/metal.blade)
handles Linux I/O and declares the host and hardware assumptions.

```sh
./examples/unikernel/check.sh build
build/metal build/metal.elf
```

Expect one E008 diagnostic from the script's stack test. It runs `build/metal`
without arguments to write the image. Passing a path checks the file instead.
Do not run the guest on the host.
