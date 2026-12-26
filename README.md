# Blade

Blade is a systems language with a self-hosting compiler for x86-64 Linux.
A native `build` checks machine code before writing a standalone ELF.

## Build and run

Use a trusted checkout on a writable filesystem that permits execution.
Run from its root. [Bootstrap](bootstrap.sh) needs only POSIX `/bin/sh`,
`mkdir`, `chmod` and `cmp`. No C compiler or Python is required.

```sh
./bootstrap.sh build
build/blade_rel build --nonfunc examples/fizzbuzz.blade src/std/host.blade \
  src/std/entry/host_linux.blade src/std/io.blade src/std/entry/stream.blade -o build/fizzbuzz
build/fizzbuzz
```

[FizzBuzz](examples/fizzbuzz.blade) prints 100 lines starting with `1`, `2`
and `Fizz`. Pass each imported file, including [Io](src/std/io.blade), before `-o`.
`--nonfunc` adds [resource checks](docs/architecture.md#resource-checks).

## Check and test

```sh
build/blade_rel --help
build/blade_rel fmt examples/fizzbuzz.blade >build/formatted.blade
build/blade_rel audit --status examples/fizzbuzz.blade src/std/host.blade \
  src/std/entry/host_linux.blade src/std/io.blade src/std/entry/stream.blade
build/blade_rel verify build/fizzbuzz
```

`fmt` prints canonical source. Never redirect it over the input.
The [audit](docs/architecture.md#contract-proof-status) proves that
`App.app` and `LinuxHost.main` each return at most 1. It does not prove
that the program prints the right words.
`verify` repeats the image check without reading source.

```sh
./check.sh --built build >build/audit.txt
./test.sh --full
```

[check.sh](check.sh) compares Dev and Release reports. [test.sh](test.sh)
bootstraps again. Expect diagnostics from negative tests and a final `PASS`.
These scripts also use `rm`, `mktemp`, `cp`, `cat`, `dd`, `grep`, `ln` and `wc`.
Tests need `/proc` and about 800 MB for the largest workload.

## Guides

- Declare an [algebraic effect](docs/language.md#effects-and-handlers) with
  `(effect ...)`, request it in `(uses ...)` and bind it with `(handle ...)`.
  [Specialization](docs/architecture.md#effect-specialization) emits direct calls.
- [Stage a Hiccup template](examples/html_template/README.md) to generate a
  renderer that writes UTF-8 fragments with [Html](src/std/html.blade).
- Build a Multiboot2 guest in the [`(pure)`](docs/architecture.md#sans-io) module MetalImage.
  [Metal](examples/README.md#inspect-a-multiboot2-guest) handles Linux I/O.

## Measurements

Seed bytes: hex0 257 + asm0 1,283 = 1,540. Lisp0: 7,173 bytes.

At `bb27787`, `blade0` was 616,767 bytes. Dev (501,355 bytes) and Release
(500,704 bytes) rebuilt byte for byte. The audit proved 432 clauses
(68 compiler, 364 library). On a 2.90 GHz Xeon, median times were 11.42 s
for the full suite with only the 12 tools above and 18.5 ms for [TVal](src/tval.blade)
to verify the Release compiler itself, down from 32.4 ms at `69e30bf`.
