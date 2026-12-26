# Compiler architecture

After [bootstrap](../README.md#build-and-run), run `build/blade_rel` from
the repository root. [Main](../src/main.blade) selects the pipeline:

| Command | Result |
| --- | --- |
| `fmt FILE` | Canonical [S1](language.md) on stdout |
| `core FILE...` | Core syntax only |
| `check FILE...` | Core syntax plus checks for pure modules and effects |
| `audit FILE...` | S1 [contracts and trust](#source-audit) |
| `build FILE... -o ELF` | Audited x86-64 Release executable |
| `verify ELF` | Repeat the [image audit](#native-image-audit) |
| `--mode=MODE FILE... -o ELF` | Raw `dev`, `release` or `trace` image, no final audit |
| `dev INPUT ELF CERT` or `release INPUT ELF CERT` | [Translation certificate](#single-module-certificate) |
| `build --target=NAME INPUT -o OUTPUT` | [Cross-compile](#cross-target-writers) for `arm64` or `wasm32` |

Supply imports explicitly. Native builds accept `--cache`, `--invariants`
and `--nonfunc` once each before inputs. A [manifest](language.md#conditional-compilation)
can replace the list. Its `--target NAME` selects a row, not a backend.

## Bootstrap

Seed bytes: hex0 257 + asm0 1,283 = 1,540. Lisp0: 6,994 bytes.

[Bootstrap](../bootstrap.sh) decodes [hex0](../seed/hex0.hex), which decodes
[asm0](../seed/asm0.hex). This assembler builds [Lisp0](../lisp/lisp0.asm).
The interpreter runs [boot.lisp](../boot/boot.lisp) on `src/*.blade` to
produce `blade0`. Boot erases proof annotations and purity markers unchecked.

Each stage rebuilds the same sources. Dev requires `blade1 = blade2`.
Release requires `blade_rel0 = blade_rel2 = blade_rel` byte for byte,
including a build from Dev. `blade1` and `blade_rel0` verify themselves.
This shows reproducibility, not correctness. The [seeds](../test/blade/check_verify_seed.sh)
assume Linux x86-64 entry, including zero in RDX for hex0.

## Source audit

[Lex](../src/lex.blade) and [Parse](../src/parse.blade) build a preorder
tree. [Fmt](../src/fmt.blade) prints it without type checking. `audit`
reports public headers, axioms and transitive trust, including private
assumptions. Exported functions need nontrivial specs. Missing imports may
appear as external. Pure modules and effects require providers and trigger
body checks under both `check` and `audit`.

```sh
audit_fizzbuzz() {
    build/blade_rel audit "$@" examples/fizzbuzz.blade src/std/host.blade \
        src/std/entry/host_linux.blade src/std/io.blade src/std/entry/stream.blade
}
audit_fizzbuzz
audit_fizzbuzz --status
build/blade_rel audit --strict test/blade/effects_contract.blade
```

### Contract proof status

`--status` and `--strict` add proof preflight. FizzBuzz reports
`ensures [proved] (<= result 1)` for both `App.app` and `LinuxHost.main`.
Neither clause specifies stdout. Other exports have unproved clauses,
so `--strict` rejects the full FizzBuzz build.

- `[proved]` requires [Kernel](../src/kernel.blade) replay of every conjunct
  at every observed site. Absent or skipped checks leave `[unproved]`.
  Failed verification conditions stop preflight.
- `requires` covers supplied calls, not callee assumptions or future clients.
  `ensures` covers checked returns including fallthrough.
- For `(for i 0 n ...)` with stable unsigned `n`, replay can prove
  `(<= i n)` at entry and back edges, including increment safety.
  Assignment, shadowing or reference escape can invalidate this.
- Struct `inv` gets field-name checks, not preservation. Resource bounds
  remain unproved. Audit checks no machine image.

`--strict` exits 6 for unproved exported preconditions, postconditions or
struct invariants, not private clauses, loop invariants or bounds alone.
[check.sh](../check.sh) checks imports, formatting and Dev/Release report
parity. By default it checks compiler, library and documented seed sizes.

## Native compilation

[Direct](../src/direct.blade) resolves imports, specializes generics and
effects, checks layouts and types, runs preflight and links x86-64 code.
Aggregates pass by address. Aggregate results need a hidden destination.
Trace writes selected events to stderr. Explicit builds accept 62 files
minus one per option word. Specializations share the input limits of
under 2 MiB, 262,143 usable nodes and 4,096 declaration slots.

Direct reasons about unsigned intervals, affine expressions and slice
indices. Verified guards can still trap. Reuse of result bounds requires
checked returns and caller obligations. Literal bounds can stand alone.
Opaque predicates and circular assumptions never justify calls.

### Resource checks

`--nonfunc` checks struct preservation and a restricted cost and
termination model. Steps include declared callee costs. Heap charges count
failed `mmap` requests too, without credit for `munmap`. These bounds do
not measure elapsed time or resident memory.

[Unknown costs fail](../test/nonfunc_native.sh). Use literal loop limits
or unaliased unsigned locals constrained by assertions or early returns.
Snapshot slice lengths. The [compiler contracts](../test/blade/check_contracts.sh)
separately require exact stage-0 stack peaks.

### Struct invariants

`--invariants` checks all functions without requiring cost proofs:

```sh
build/blade_rel build --invariants src/arena.blade test/blade/nonfunc/arena.blade -o build/arena
build/arena
```

Compare unsigned fields, literals and slice lengths. [Arena](../src/arena.blade)
requires `(<= self.used (len self.data))`. Constructors and zero initialization
must establish all clauses. Stores must preserve them. Reset counts before
shrinking capacity. Calls preserve validity, not values. Checks assume typed
storage and valid lifetimes. Unsupported aliases and clauses fail. Avoid
references to invariant fields, `ref-window`, byte reinterpretation and
checked objects nested in records, arrays or enum payloads.

### Sans-I/O

`(pure)` checks every function, even unused private helpers, and follows
all branches into unmarked providers. Templates need concrete instances.
Both defining and instantiating modules matter. This holds across native
modes and selected rows. The manifest itself cannot declare `(pure)`.

Pure code may compute, trap and update explicit storage. It cannot use
ambient I/O, raw pointers, heap allocation, nonzero heap budgets, axioms,
trust, unresolved calls or call cycles. Trace cannot instrument this
closure. Violations fail with E056 before cache or image publication.
Purity does not prove termination or behavior.

Declare each aggregate parameter once under `read` or `write`. Write only
through locals or `write` parameters. Even incoming calls require mutable
arguments with known roots distinct from all other borrowed roots. Windows
of one buffer share a root. External callers must preserve disjointness
and storage lifetimes.

In the [console replay audit](../examples/README.md#replay-with-an-in-memory-console),
look for `App.app` on the `pure Replay` line. `LinuxHost` makes no such claim.

### Effect specialization

Direct specializes each function for its [handler bindings](language.md#effects-and-handlers),
not state values. Specialization cycles fail. Limits are 4,096 declarations
and 64 simultaneous loans. An `open App.app` audit line lists required
effects. It does not certify the unbound body or its cost.

Dispatch uses direct calls without a method table or heap. Stateless
handlers add no argument. Stateful calls thread a writable reference
subject to root checks. Simple forwarding can disappear entirely. Static
dispatch does not make state updates or escapes free. Direct checks purity
and constant-time policy after specialization. `--nonfunc` charges inferred
method costs including loop multiplicities.

Aborting handles get lexical tags, at most 32 per build. Only callees
with outstanding escapes return a tag in RDX alongside the RAX payload.
Zero resumes the call. Matching tags discard pending operands and finish
the subject. Other valid tags propagate. Invalid tags trap. Aborting
programs also check struct invariants.

Contracted methods stay separate. Audit combines their evidence.
[Proof.Step.advance](../test/blade/effects_contract.blade) has one handler,
one call and one normal exit. Without calls `requires` remains unproved.
Without normal exits `ensures` remains unproved.

### Proof cache

`--cache` writes [sidecars](../src/cache.blade) beside sources. Imports
must be acyclic. A different valid key causes a miss. Damaged pairs fail.

- `.biface` binds profile, ordered dependencies, headers including private
  assumptions and specializable bodies. Templates and pure modules bind
  complete bodies. Policy includes marked roots. Effects bind all selected
  source bytes and specialization decisions.
- Manifest keys include bytes, path, row index and options, not inactive
  provider contents. Row changes can replace the pair.
- `.bproof` binds certificates to the interface digest and exact source.
  [Hits](../test/blade/check_cache.sh) still require regenerated conditions,
  replay and all applicable purity and invariant checks.

### Native image audit

`build` runs [TVal](../src/tval.blade) before publishing. `verify` accepts
images up to 4 MiB. Raw Release may emit instructions TVal rejects.
TVal decodes ELF control flow against the embedded `BLADETV1` table,
checking frames, calls and stack peaks. Unknown instructions and unbounded
call cycles fail. Stack fuel traps on exhaustion without proving termination.

For `(meta ct true)` functions TVal checks possible secret flow to branches,
addresses and restricted instructions. Public facts must hold across
[incoming paths](../test/blade/ct_verify_chacha20.blade). This cannot guarantee
hardware timing. `verify` checks neither authenticity nor source correspondence.

### Diagnostics

[Diag](../src/diag.blade) prints `--> file:line:column` for source errors
on stderr. Secondary spans start with `:::`. See the [diagnostic tests](../test/blade/check_diagnostics.sh).

## Single-module certificate

Use `dev` or `release`, not `--mode`. With the [demo](language.md#a-complete-program):

```sh
build/blade_rel release build/demo.blade build/checked build/demo.btv
```

This subset accepts unsigned integers, booleans and slices, not effects or
`(pure)`. Limits are 1 MiB, 64 functions and 256 intermediate instructions
per function. `main` may take a `u64` argument count excluding program name.

[Check](../src/check.blade) checks types and capabilities. [Mir](../src/mir.blade)
lowers functions. [Vcgen](../src/vcgen.blade) generates conditions. Kernel
checks [solver](../src/solver.blade) evidence. TVal replays the translation
certificate using intermediate code and generation plans. Publishing the
executable and `BTV1` is not atomic. `verify` cannot consume `BTV1`. Both
pipelines trust the frontend, obligation generation, Kernel and machine
models. Replay cannot establish completeness of obligations.

## Cross-target writers

Both take one file up to 1 MiB. Neither accepts `(pure)` nor runs TVal.
Compile the same [parser](../test/blade/effects_portable.blade) for both:

```sh
build/blade_rel build --target=wasm32 test/blade/effects_portable.blade -o build/parser.wasm
build/blade_rel build --target=arm64 test/blade/effects_portable.blade -o build/parser.arm64
./test/blade/check_effects.sh build
```

### Portable effects

Use a closed freestanding module without `main`, imports, host capabilities,
generics, raw memory or constant-time metadata. Export functions, not
effects. Use `u32`, `bool` or `unit` answers, writable record parameters
for state and `(meta checked-slices true)` for slices.

Direct checks specialization, operation contracts, state access, invariants
and steps. Both targets lower its checked tree, not temporary native code.
State costs one address. Only escaping private calls return two i32 values,
payload then tag (`w0` and `w1` on ARM64).

Both check stack on acyclic call graphs. Wasm charges four bytes per
parameter, local and live operand, not engine stack. At calls add the
callee peak to the caller frame and operands below the arguments.
ARM64 adds aligned frames, live spills and callee peaks. [Tests](../test/blade/check_effects.sh)
check limits, translated ARM64 execution and, with Node, Wasm execution.

### Wasm32

[Wasm32](../src/wasm32.blade) emits import-free modules with up to 64
functions and 127 live i32 slots per function including parameters and
temporaries. Use `u32`, `bool`, explicit `u8` casts and `unit` results.
Without effects, `(meta linear-memory true)` enables raw memory and
stack-only i64, f32 and v128 values.

A byte or word slice takes an i32 byte address. Checked slices add an
element count, enable `len` and trap on invalid extents or indices.
Extents must fit the initial two pages (131,072 bytes) even after growth.
Raw operations bypass checks. Keep writes clear of the optional u32 table
at zero and following unterminated strings, at most 65,536 padded bytes.

Record references pass one i32 address. Fit the record in initial memory.
Use alignment 1 or 4 and ordered, disjoint, naturally aligned `u8` or `u32`
fields. Named types must match. No nested records, by-value aggregates,
local arrays or slice results. Only checked effects accept struct invariants.
The [validator](../test/wasm32_native/check_pure.sh) compares stages and
checks structure without executing Wasm.

### ARM64

[ARM64](../src/arm64.blade) encodes [explicit instructions](../test/arm64/hello.blade)
or lowers a module exporting only `run` through Wasm32 stack instructions.
The default ELF is callable. Pass scalars or byte offsets, using Wasm's
slice convention. Three words use `w0–w2` and base `x3`. Two checked slices
use `w0–w3` and base `x4`. Return one i32 in `w0`.

Checked calls need at least 131,072 bytes at a word-aligned base. Entry
initializes static data each time. Invalid extents, indices or record
alignment trigger `BRK #1`. Internal calls take up to eight words. Leaves
support eight operand slots, callers twelve. Floating-point and vector
values must stay in the first eight.

### ARM64 Linux filters

`(meta arm64-linux true)` selects a stdin/stdout process. Startup maps 128 KiB:

| Byte offset | Contents |
| ---: | --- |
| 0 | Word table and strings, up to 16 KiB |
| 16384 | Little-endian u32 length and optional startup string up to 16380 bytes |
| 32768 | Input up to 32768 bytes |
| 65536 | Output up to 65536 bytes |

Each nonempty read calls `run(32768, count, 65536)`. Checked filters use
byte slices with a fourth output capacity word, 65536. Return the number of
bytes to write. Startup retries short writes and exits 0 at EOF or 65 on
mapping, I/O or size failure. These accesses are not sandboxed.

The [simulator](../test/arm64/sim.blade) translates ELF on x86-64. Use
`--linux` for [filters](../examples/README.md#portable-block-filters).
[Callable mode](../test/arm64/check.sh) rejects syscalls. Pass six little-endian
u32 words (three arguments, input size, result offset and size), then input.
`--slices` adds a second count before input. Bounds and alignment traps exit 67.

## Independent tests and measurements

[Profiles](../bench/profile_size.sh) label reproduced images. The
[scoreboard](../bench/scoreboard.sh) compares timed rebuilds byte for byte.
[Workloads](../bench/run_native.sh) check raw Release results.
[Independent suites](../test/run_all.py) also need Python and C compilers.
