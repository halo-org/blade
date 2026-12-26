# Blade

Blade is a systems language with a self-hosting compiler for x86-64 Linux.
A native `build` checks machine code before writing a standalone ELF.

## Design principles

Blade keeps the trusted base small, makes capabilities and costs explicit
and checks machine code before publishing an executable.

- Zero-dependency bootstrap: The compiler builds itself from a small
  machine-code seed through Lisp0 using only POSIX shell utilities.
  Dev and Release stages must reach byte-for-byte fixed points. See
  [Bootstrap](docs/architecture.md#bootstrap).
- Checked builds and explicit trust: Every native `build` runs
  [TVal](src/tval.blade) on the emitted ELF to check control flow, stack
  peaks and the `(meta ct true)` constant-time policy. Source
  [audit](docs/architecture.md#source-audit) reports public contracts,
  axioms and transitive trust, and `--status` replays proof obligations
  in [Kernel](src/kernel.blade) to separate proved clauses from unproved
  ones.
- Explicit capabilities and Sans-I/O: Functions list storage access, OS
  calls and effects in `uses`. Modules marked [`(pure)`](docs/architecture.md#sans-io)
  forbid ambient I/O, raw pointers, heap allocation, axioms and call
  cycles across their call graph. [Algebraic effects](docs/language.md#effects-and-handlers)
  decouple logic from host bindings such as [Host](src/std/host.blade)
  and [specialize](docs/architecture.md#effect-specialization) to direct
  calls.
- Static budgets and caller-owned storage: Functions declare `stack`,
  `steps` and `heap` limits, with `heap` defaulting to zero. `--nonfunc`
  checks [resource bounds](docs/architecture.md#resource-checks) and
  [struct invariants](docs/architecture.md#struct-invariants) over
  bounds-checked, caller-owned storage with no garbage collector or
  runtime.
- Canonical syntax and portable targets: Source follows one
  [S-expression grammar](grammar/blade.ebnf) with canonical formatting,
  explicit imports and checked [manifests](docs/language.md#conditional-compilation).
  Freestanding checked subsets also target [ARM64 and Wasm32](docs/architecture.md#cross-target-writers).

Blade optimizes for:

- Trusted base and codebase size: minimal `hex0`, `asm0`, `Lisp0`,
  `Kernel` and `TVal`, zero external build dependencies and a compact
  language, compiler and standard library.
- Runtime speed: native x86-64 throughput compared against GCC `-O3` in
  [run_native.sh](bench/run_native.sh) and Wasm32 speed in V8 compared
  against Clang `-Oz` and `-O3` in [wasm32_native](test/wasm32_native/Makefile).
- Binary size: small standalone ELFs, small compiler images and compact
  ARM64 and Wasm32 modules with no libc or runtime overhead.
- Build and verification speed: fast cold bootstrap, fast clean and
  [cached](docs/architecture.md#proof-cache) self-compiles in
  [scoreboard.sh](bench/scoreboard.sh) and fast `TVal` checks.
- Tight static costs and zero-cost abstractions: zero heap allocation by
  default, exact stack and structural step limits and monomorphized
  generics and effects with no dispatch tables or heap cost.
- Proof coverage and deterministic testing: more machine-proved contract
  and loop clauses, sound checks with explicit trust boundaries and pure
  in-memory replay of stateful and effectful code under injected faults
  and schedules.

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

Seed bytes: hex0 257 + asm0 1,283 = 1,540. Lisp0: 6,994 bytes.

At `bb27787`, `blade0` was 616,767 bytes. Dev (501,355 bytes) and Release
(500,704 bytes) rebuilt byte for byte. The audit proved 432 clauses
(68 compiler, 364 library). On a 2.90 GHz Xeon, median times were 11.42 s
for the full suite with only the 12 tools above and 18.5 ms for [TVal](src/tval.blade)
to verify the Release compiler itself, down from 32.4 ms at `69e30bf`.
