# Blade

Blade is a systems language with a self-hosting compiler for x86-64 Linux.
It emits standalone ELF executables. A native `build` checks the machine
code before writing it. To see which source contracts the compiler can
prove, use `audit --status`.

## Build and run

Run from the repository root on x86-64 Linux. Use a writable filesystem
that permits execution. The bootstrap runs code from this checkout. It
needs only POSIX `/bin/sh`, `mkdir`, `chmod` and `cmp`.

```sh
./bootstrap.sh build
build/blade_rel build examples/fizzbuzz.blade src/std/io.blade -o build/fizzbuzz
build/fizzbuzz
```

[FizzBuzz](examples/fizzbuzz.blade) prints 100 lines starting with `1`,
`2` and `Fizz`. Pass **every imported module** before `-o`. For example,
`(import Io)` names a module. The compiler does not search for its file,
[src/std/io.blade](src/std/io.blade).

Seed bytes: hex0 257 + asm0 1,283 = 1,540. Lisp0: 7,173 bytes.

[bootstrap.sh](bootstrap.sh) builds and verifies both Dev (`blade1`) and
Release (`blade_rel`) compilers and checks that each rebuilds itself byte
for byte. Without a directory argument, it writes to `build/bootstrap/`.

## Check and test

```sh
build/blade_rel audit --status examples/fizzbuzz.blade src/std/io.blade
build/blade_rel verify build/fizzbuzz
./check.sh --built build
./test.sh --full
```

- `verify` repeats the native image check without reading source files.
- [check.sh](check.sh) checks compiler and standard library formatting,
  syntax, imports and audits. Pass source paths to check your own modules.
  Omit `--built build` to bootstrap in a temporary directory.
- [test.sh](test.sh) rebuilds from the seeds and runs native tests and eight
  workload checksums. Omit `--full` for the shorter suite.

The scripts also use `rm`, `mktemp`, `cp`, `cat`, `dd`, `grep`, `ln` and `wc`.
Tests need Linux `/proc` and about 800 MB for the largest workload.
Neither the build nor the native tests require Python or a C compiler.

## Guides

- [Write Blade](docs/language.md): S1 syntax, contracts, generics and manifests
- [Run examples](examples/README.md): filters, protocol replay and a guest image
- [Compiler architecture](docs/architecture.md): bootstrap, verification limits,
  ARM64 and WebAssembly, host tests and benchmarks
