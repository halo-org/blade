# Blade

Blade is a statically typed systems Lisp for x86-64 Linux. Its compiler,
written in Blade, aims to keep builds fast while checking contracts, resource
limits and machine code. It produces standalone executables without a C
toolchain, external linker or garbage collector.

## Build a word counter

Start at the root of a trusted checkout on a filesystem that allows execution.
The bootstrap needs only POSIX `/bin/sh`, `mkdir` and `chmod`.

```sh
./bootstrap.sh build
build/blade_rel build --nonfunc --std=LinuxHost examples/wc.blade -o build/wc
printf 'red green\n' | build/wc
```

The output `1 2 10` means one newline, two words and ten bytes.

## Read the code

Each file defines one module. [wc.blade](examples/wc.blade) exports `app`
and imports `Host`. The declaration `(uses Console)` requests console access.
`--std=LinuxHost` supplies `main` and connects the console to Linux. The
[host tests](test/blade/check_host.sh) connect it to memory buffers instead
to simulate short reads and failed writes.

Here is how `count` detects the start of a word:

```lisp
(let inside (and (!= b 32) (or (< b 9) (> b 13))))
(set! c.words (+ c.words (u64 (and inside (not c.inside)))))
(set! c.inside inside)
```

Read the operator first. `(!= b 32)` asks whether byte `b` differs from a
space. `let` names a value. `set!` updates a variable or field. `u64` converts
true to one and false to zero, so `c.words` increases only on entering a word.
Passing `c` by reference preserves `c.inside` across reads. A word spanning
two buffers counts once.

A function declares parameters and a result type. It can also declare effects
(`uses`) and resource limits (`bounds`). Its last expression gives the result.
`return` exits early.

In native code, `if`, `cond` and `match` can also supply a value inside a
larger expression. Only the selected branch runs. Use `body` for several
steps; its last expression supplies the branch value.

```lisp
(let sign (if negative 1 0))
(let width (cond (on (< n 128) 1) (on (< n 16384) 2) 3))
(let value (match option (case Empty 0) (case Full x (body x))))
(set! (at buffer i) value)
(advance cursor)
```

A payload arm binds its value before the `body`. Name every variant once.
The indexed `set!` is equivalent to `(put buffer i value)`. A call such as
`(advance cursor)` can stand on its own when it returns `unit`. Use the
explicit `call` form to discard a non-unit result.

## What the checks establish

```sh
build/blade_rel audit --strict --std=LinuxHost examples/wc.blade
build/blade_rel cost --std=LinuxHost examples/wc.blade
build/blade_rel verify build/wc
```

**Contracts.** A `spec` states what callers must supply (`requires`) and what
the function promises (`ensures`). For `App.app`, `ensures [proved] (<= result 1)`
limits the return value to zero or one. It says nothing about the printed
counts.

`audit` lists public contracts and assumptions. `--status` shows proof results
but assumes well-typed bodies and allows missing imports. `--strict` requires
all imports, checks concrete function bodies and exits 6 for unproved
exported contracts or struct invariants. Private claims can remain unproved.

**Resources.** `audit` leaves bounds unproved. `build --nonfunc` checks stack,
heap and steps, rejecting unknown costs. Heap counts bytes requested, not
live storage. Steps count work, including calls, not time. This build also
checks struct invariants like the [meter's limit](examples/meter/meter.blade)
of 100 ticks.

Omit `bounds` on a native function to infer all three limits. This enables
resource checks for the whole build. Explicit limits are ceilings. For
example, `(bounds (stack 64) (steps 100))` allows no heap allocation.

`cost` runs the same checks as `build --nonfunc` without writing an executable.
Each row identifies a function and its machine-code frame. Follow `via` to
find the largest contributing calls. `repeat` includes enclosing loops.
`charged` counts a callee's declared limits when present. `inferred` uses its
body instead. The check uses `charged` to compute the remaining `spare`.

**Machine code.** Native `build` checks control flow, calls and stack use.
`verify` repeats those checks without source. For `(meta ct true)` functions,
it looks for branches and addresses that depend on secrets. It does not
measure timing or prove that the executable matches its source.

Raw `--mode=dev`, `--mode=release` and `--mode=trace` skip the final machine
check only when all functions declare bounds. ARM64, Wasm32 and certificate
builds require explicit bounds.

## Test what the contract leaves open

**Mutation testing** changes one expression or statement at a time.
`./test/mutation/check.sh build` reports which changes the compiler, proofs
or tests catch. A surviving change can reveal a missing test.

For example, replacing `(> b 13)` with `(>= b 13)` still counts `red green`
correctly but treats a carriage return as part of a word.
`printf 'red\rgreen\n' | build/wc` prints `1 2 10`. The changed version prints
`1 1 10`.

To see possible changes without running tests, use
`build/blade_rel mutate --list examples/wc.blade`. Each record gives a
mutation number, file number, line, column and kind. Numbers start at one.
`--all` adds byte edits. Ranges start at zero and exclude the end byte.
`--index N` prints the formatted module with change `N`, not the other
input files. Keep the same file order when selecting a change.

**Deterministic simulation testing (DST)** uses a seed to reproduce event
order, timing and faults. Run `./test/blade/check_dst.sh build`. Seed 32
exposes an injected bug in a [replicated log](test/blade/dst_test.blade):
a restart loses acknowledged data. The test reduces the failing sequence
from 38 turns to 8 and replays it.

## Work with modules

Run `build/blade_rel --help` for all commands. Put `--std` before source
files to resolve standard library imports. From another working directory,
use `--std-dir DIR` to read `DIR/catalog` and resolve imports relative to it.
There is no fallback to the checkout.

- `fmt FILE` prints formatted source. Never redirect it over the input.
- `inspect FILE...` shows declarations without proving them.
- `check FILE...` checks syntax and purity. Pure code can update buffers
  but cannot perform external I/O.
- `build FILE... -o OUT` builds a native program. Export one `main` taking
  no arguments and returning `u64`.

To query a specific declaration, supply its module and all imports:

```sh
build/blade_rel inspect --callers App.count --std examples/wc.blade
```

The result, `(callers App.count App.count-input)`, lists direct callers only.
Use `--describe` for the signature and contract, or `--effects` for the
function's declared uses and those of reachable functions. A caller can
handle a reachable effect locally. `--why-unproved` lists audit gaps,
distinguishing missing caller evidence from partial proofs.

## Repository guide

- [examples/](examples/) includes a [counter](examples/meter/) and an
  [HTTP status board](examples/status_app/).
- [grammar/](grammar/blade.ebnf) defines the syntax. [src/](src/) contains
  the compiler and [standard library](src/std/catalog).
- [test/](test/) covers successes and expected failures.
  [bench/scoreboard.sh](bench/scoreboard.sh) reports build times and sizes.

[bootstrap.sh](bootstrap.sh) builds the compiler from [seed/](seed/),
[lisp/](lisp/) and [boot/](boot/). The first pass ignores proofs and purity.
Dev and Release must each reproduce themselves byte for byte. This checks
reproducibility, not correctness.

Seed bytes: hex0 257 + asm0 1,268 = 1,525. Lisp0: 6,994 bytes.

```sh
./check.sh --built build >build/audit.txt
./test.sh --full
```

`check.sh` checks formatting, imports, seed sizes and agreement between
Dev and Release audits. The full suite rebuilds from the seeds. It needs
standard shell utilities, `/proc` and about 800 MB of memory. Expect
diagnostics from deliberate failures and a final `PASS`.

After bootstrap, compile the native runner to rerun a single
[library](test/runner/library.cases), [cryptography](test/runner/crypto.cases),
[system](test/runner/system.cases), [language](test/runner/language.cases)
or [optimizer](test/runner/optimizer.cases) suite. Pass its name (the first
column) and a new scratch directory. The
[diagnostics](test/runner/diagnostics.cases) and [CLI exit checks](test/runner/cli.errors)
use the same runner:

```sh
build/blade_rel build src/lex.blade src/parse.blade src/std/encoding/io.blade \
  src/std/system/fd_io.blade test/blade/support.blade test/runner/*.blade -o build/runner
build/runner decisions build/decisions-run
build/runner json build/json-run
build/runner sha512 build/sha512-run
build/runner diagnostics build/diagnostics-run
build/runner cli_errors build/cli-errors-run
```

The runner leaves the scratch directory for inspection. Use a path without
spaces or `@`. The full suite creates and cleans its own directories.
Use `chacha20-trace` for just the ChaCha20 trace comparisons or
`x25519-million` to include the slow RFC 7748 million-iteration test.
