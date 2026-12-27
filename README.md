# Blade

Blade is a systems language for x86-64 Linux. Its compiler is written in
Blade and checks machine code before writing a standalone executable. The
goals are fast builds, fast checked programs and a small, inspectable seed.
No C toolchain, external linker or garbage collector is needed.

## Build a word counter

Start at the root of a trusted checkout on a writable filesystem that allows
execution. You need only POSIX `/bin/sh`, `mkdir` and `chmod`.

```sh
./bootstrap.sh build
build/blade_rel build --nonfunc --std=LinuxHost examples/wc.blade -o build/wc
printf 'one two\n' | build/wc
```

The output `1 2 8` means one newline, two words and eight bytes.

[wc.blade](examples/wc.blade) declares the module `App`. It exports `app`
and imports [Host](src/std/host.blade). With `(uses Console)`, `app` requests
reads and writes without making system calls.
[LinuxHost](src/std/entry/host_linux.blade) supplies `main` and connects
those requests to standard input, output and error.

Try `build/blade_rel audit --std=Replay examples/wc.blade`. Look for `App.app`
on the `pure Replay` line. [Replay](src/std/entry/host_mem.blade) supplies a
memory console instead of `main`. A `(pure)` module can update buffers but
cannot use external I/O, raw pointers, heap allocation, axioms or call cycles,
even through helpers. The [host tests](test/blade/check_host.sh) replay the
same code with short reads and failed writes.

## What the checks mean

```sh
build/blade_rel audit --status --std=LinuxHost examples/wc.blade
build/blade_rel verify build/wc
```

**Contracts.** `audit` shows public contracts and assumptions, including those
from dependencies. Missing modules can appear as external assumptions.
With `--status`, [Kernel](src/kernel.blade) replays proofs. Here
`ensures [proved] (<= result 1)` limits the return values of `App.app` and
`LinuxHost.main`. It says nothing about the printed counts. A proved `requires`
covers supplied calls, not future clients.

Use `--status` to explore partial code. Proofs assume well-typed bodies.
`--strict` requires all imports and type-checks concrete function bodies
before reporting proofs. A library needs no `main`. Generic templates are
checked through their instances. Unproved exported contracts or struct
invariants make `--strict` exit 6.

A `(by name)` label alone proves nothing. Inside `proof`, `show` and `assert`
are unsupported: `audit --status`, `audit --strict` and `build --nonfunc`
reject them. Put a postcondition in `ensures` or a runtime check in the body.

**Resources.** Audit leaves bounds unproved. Native `build --nonfunc` checks
stack, steps, heap and struct invariants. Unknown costs fail. Steps include
calls and do not measure time. Heap defaults to zero and counts bytes
requested, not live bytes. Use `--invariants` for the struct checks alone.

**Machine code.** Native `build` runs [TVal](src/tval.blade). `verify` repeats
its control flow, call and stack checks without source. For `(meta ct true)`
it checks secret data flow, not hardware timing. This does not establish that
an image matches its source. Raw `--mode=dev`, `--mode=release` and
`--mode=trace` skip the final check.

## Write and build your own program

Use one [module](grammar/blade.ebnf) per file. Put the operator first, as in
`(+ c.bytes size)`. A function or effect handler method can end with a value.
`(body (+ x y))` and `(body (return (+ x y)))` compile to the same code.
Use `return` inside nested blocks or to exit early.

For an opaque record, declare `(type Meter Rep)` and `(struct Rep (n u64))`.
Export `Meter` and functions to construct and read it. Keep `Rep` private.
Other modules can copy a `Meter` but cannot construct one from fields,
create one by zero initialization or access `m.n`.

Declare `bounds` on each function. Audit requires a
`spec` on exported functions. Keep storage alive while slices refer to it.
A read-only slice parameter cannot be reassigned. For a byte slice `s`,
use `(var rest (slice u8) s)` and reassign `rest`. The copy contains the
address and length, not the bytes.

Blade specializes [generics](test/blade/generics_fn.blade) and
[effect handlers](test/effects/contract.blade) at compile time
without a dispatch table.

Invoke `build/blade_rel` directly from your build tool. See `--help` for
command forms. Diagnostics go to stderr. `fmt FILE` prints canonical source
to stdout. Never redirect it over the input.

- **Native builds.** Export one `main` taking no arguments and returning
  `u64`. List sources before `-o`. From the checkout root, put `--std` last
  before the files to fill missing imports from `src/std`. `--std=LinuxHost`
  and `--std=Replay` also select an entry module. For acyclic imports,
  `--cache` writes `.biface` and `.bproof` beside sources and replays proofs.
  Use `--cache=DIR` to store them by module name in an existing directory.
- **Conditional imports.** Replace the files and `--std` with
  `--manifest FILE --row NAME`. Include the clients you ship when running
  `check --manifest FILE --all-rows`. Providers of the same module must
  match in purity and [exported declarations](test/conditional/platforms.blade)
  in export-list order. This comparison excludes bounds, private layouts
  and behavior. Only x86-64 Linux rows build.
- **Other outputs.** `build --target=arm64` and `build --target=wasm32` take
  one file in a [restricted subset](test/blade/check_portable.sh) and skip
  TVal. For a native subset, the separate `release FILE ELF CERT` command
  emits a translation certificate. `verify` cannot read certificates.

## Run examples and integration checks

Pass `build` to each script, as in `./test/blade/check_effects_demo.sh build`.

- [Color converter](test/blade/check_effects_demo.sh): normalize `#cF0` to
  `#CCFF00` or exit a handler early on a bad digit.
- [HTML template](test/blade/check_html_template.sh): generate a renderer
  at build time. Keep inputs separate from output. Use the fragment only
  as HTML content with a trusted HTTP(S) base, not in scripts or attributes.
- [Status board](test/blade/check_status_app.sh): process up to three HTTP
  requests in 512 bytes from stdin through EOF, not a socket.
- [Multiboot2](examples/unikernel/check.sh): inspect a guest image.
  Do not run the guest on the host.

## Reproduce the compiler

Seed bytes: hex0 257 + asm0 1,268 = 1,525. Lisp0: 6,994 bytes.

[Bootstrap](bootstrap.sh) decodes [hex0](seed/hex0.hex), which decodes
[asm0](seed/asm0.hex). The assembler builds [Lisp0](lisp/lisp0.asm), which
runs [boot.lisp](boot/boot.lisp) to compile `src/*.blade`. This first pass
ignores proofs and purity. Dev and Release must each rebuild byte for byte.
This tests reproducibility, not correctness.

```sh
./check.sh --built build >build/audit.txt
./test.sh --full
```

`check.sh` checks formatting, imports, seed sizes and agreement between Dev
and Release audits. The full suite bootstraps again. Expect diagnostics
from negative tests and a final `PASS`. Tests need `/proc`, about 800 MB and
`cmp`, `rm`, `mktemp`, `cp`, `cat`, `dd`, `grep`, `ln` and `wc`. Run
`./bench/scoreboard.sh --cache` for cold and cached build times. The separate
[reference suites](test/run_all.py) require Python, Make and C compilers.
