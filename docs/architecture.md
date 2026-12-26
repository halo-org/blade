# Compiler architecture

[Main](../src/main.blade) chooses the pipeline by command, not file count.
Use [native `build`](../README.md#build-and-run) for applications. The
commands below follow `build/blade_rel`.

| Command | What it checks or produces |
| --- | --- |
| `fmt FILE` | Canonical [S1](language.md) on stdout |
| `check FILE...` or `core FILE...` | Core syntax, not types or proofs |
| `audit FILE...` | [Source contracts and trust](#source-audit) |
| `build FILE... -o ELF` | Release x86-64 executable after [native audit](#native-image-audit) |
| `verify ELF` | Native audit of an existing Direct image |
| `--mode=dev FILE... -o ELF` | Raw Dev image without the final audit |
| `--mode=release FILE... -o ELF` | Raw Release image without the final audit |
| `--mode=trace FILE... -o ELF` | Raw image that writes selected events to stderr |
| `dev INPUT ELF CERT` or `release INPUT ELF CERT` | [Single-module translation and certificate replay](#single-module-certificate) |
| `build --target=arm64 INPUT -o ELF` | [AArch64 ELF](#arm64) |
| `build --target=wasm32 INPUT -o WASM` | [Freestanding WebAssembly](#wasm32) |

## Bootstrap

Seed bytes: hex0 257 + asm0 1,283 = 1,540. Lisp0: 7,173 bytes.

These sizes count executables, not the text that defines them.
[bootstrap.sh](../bootstrap.sh) builds from source in three steps:

1. The shell decodes [hex0](../seed/hex0.hex). That program decodes
   [asm0](../seed/asm0.hex), the assembler.
2. `asm0` assembles [Lisp0](../lisp/lisp0.asm). The interpreter runs
   [boot.lisp](../boot/boot.lisp) on `src/*.blade` to produce `blade0`.
   This boot compiler erases proof annotations without checking them.
3. Each compiler rebuilds the same ordered source list. The
   [standard library](../src/std/) is not part of the self-build.

| Mode | Build path | Required byte equality |
| --- | --- | --- |
| Dev | `blade0 → blade1 → blade2` | `blade1 = blade2` |
| Release | `blade0 → blade_rel0 → blade_rel2` and `blade1 → blade_rel` | `blade_rel0 = blade_rel2 = blade_rel` |

The driver runs `blade1 verify` and `blade_rel0 verify` on their own
images while the next builds run. The extra Release build from Dev
checks independence from the compiler tier. A fixed point shows byte
reproducibility on these inputs, not correctness. The host, seeds and
compiler implementations remain trusted.

The seeds assume Linux x86-64 static entry, including zero in RDX for
`hex0`. After moving Lisp0 code, run [check_verify_seed.sh](../test/blade/check_verify_seed.sh)
with `build`. It replays both seeds and checks hand-encoded `rel8` branches
against assembler-resolved targets. Count displacements from the end of
the instruction. Use a symbolic jump if the target no longer fits. Run
`make -C test/elf_audit check` for independent image and stack checks.
For example, `asm0` touches 48 bytes of stack assembling Lisp0. Its
[all-path bound](../test/blade/check_seed_elf_audit.sh) is 56 bytes.

## Source audit

[Lex](../src/lex.blade) combines an opening parenthesis and its head in one
token. [Parse](../src/parse.blade) uses LL(1) tables to build a preorder
tree. [Fmt](../src/fmt.blade) prints canonical source. Parsing a program
does not establish that a backend supports it.

`audit` accepts full S1, requires a `spec` on exported functions and
rejects some vacuous contracts. It prints compact exports, axioms and
transitive trust, including private assumptions in imported modules.
Missing modules appear as external dependencies unless the inputs include
a [pure module](#sans-io).

```sh
build/blade_rel audit examples/fizzbuzz.blade src/std/io.blade
build/blade_rel audit --status examples/fizzbuzz.blade src/std/io.blade
build/blade_rel audit --strict test/blade/audit_proved.blade test/multimodule/checked.blade
```

### Contract proof status

`--status` and `--strict` add Direct's proof preflight and report public
and private clauses. For example, the second command reports
`ensures [proved] (<= result 1)` for `FizzBuzz.main`. That bound says
nothing about which bytes appeared on stdout.

- `[proved]` requires [Kernel](../src/kernel.blade) replay at every observed
  site, including every part of an `and`. A skipped check or no checks
  means `[unproved]`. A failed verification condition stops preflight.
- `requires` covers calls in the supplied files, not future clients.
  Assumptions used inside the callee do not count as calls. `ensures`
  covers checked returns, including implicit fallthrough.
- Loop `invariant` clauses are internal. Direct checks entry and applicable
  back edges of closed loops. For `(for i 0 n ...)` with stable unsigned
  `n`, it can prove `(<= i n)` by replaying initialization, preservation
  and increment safety. Assignment, shadowing or reference escape can
  invalidate this reasoning. It does not establish other loop properties.
- A struct `inv` gets a field-name check, not a preservation proof.
  Explicit `stack`, `heap` and `steps` bounds appear separately as
  `[unproved]`. Source audit runs neither `--nonfunc` nor the image audit.

Only `--strict` fails for unproved exported `requires`, `ensures` or
`inv` clauses. It prints the report and exits 6 in this case. For example,
`build/blade_rel audit --strict grammar/examples/quicksort.blade` cannot
prove `(sorted a)`. Private clauses, loop invariants and resource bounds
alone do not cause this exit.

[check.sh](../check.sh) compares each file with its formatted bytes, then
compares Dev and Release audits and proof reports. It prints trust on stdout
and clause totals on stderr. It rejects duplicate modules and missing
imports. Use `--external NAME` to allow an external import or `--full` for
full S1 instead of Core. Without paths, it checks the compiler and library
separately and matches both documented seed lines to the executables.

## Native compilation

[Direct](../src/direct.blade) resolves imports, specializes generics,
checks layouts and types, runs preflight and emits x86-64 code. The stack
ABI passes aggregates by address and uses a hidden destination for
aggregate results. Direct links the ELF without an external toolchain.

An explicit build accepts up to 62 files without options. Each option
word takes one slot. Keep combined source below 2 MiB. Specialization
shares the source arena, 262,143 usable tree nodes and 4,096 declaration
slots with the inputs. For platform variants, replace the file list with
a [manifest](language.md#conditional-compilation).

Direct checks a restricted unsigned interval fragment, including literal
limits, some affine expressions and slice index preconditions. It can
check a generated comparison and trap before assuming the index is valid
on fallthrough. This proves the guard protects the access, not that the
program will never trap.

After checking call arguments, Direct can reuse verified result bounds
across modules. For example, [Facade](../test/multimodule/facade.blade)
uses [a helper](../test/multimodule/bounds.blade) with `(< result (len s))`.
That guarantee applies to that slice, not another with similar possible
lengths. Direct publishes bounds from supported contracts only after all
returns pass. A result bound against a literal may stand independently of
an opaque sibling clause. Opaque predicates and circular assumptions do
not become call facts.

Place each of the following options at most once before the first input
or `--manifest`.

### Resource checks

`build --nonfunc` adds struct preservation checks and a restricted model
of cost and termination. It counts structural steps including declared
callee costs. It charges cumulative `mmap` requests even if they fail,
without credit for `munmap`. These are not elapsed time or peak resident
memory. Unknown costs and unsupported termination arguments fail.

Keep loop limits explicit. A literal or an unaliased unsigned local with
a preceding assertion or early return can establish a ceiling. Snapshot
slice lengths into locals rather than assuming a descriptor cannot change.
The [resource tests](../test/nonfunc_native.sh) include rejected programs.
The [compiler contract tests](../test/blade/check_contracts.sh) separately
check stage-0 stack peaks against per-function declarations.

### Struct invariants

Use `--invariants` to check preservation without requiring cost proofs:

```sh
build/blade_rel build --invariants src/arena.blade test/blade/nonfunc/arena.blade -o build/arena
build/arena
```

Direct checks all input functions, even those unreachable from `main`.
Compare unsigned fields, integer literals or slice field lengths with
`==`, `!=`, `<`, `<=`, `>` or `>=`. Multiple clauses and `and` require every
comparison. [Arena](../src/arena.blade) requires
`(<= self.used (len self.data))`. Unsupported clauses fail.

Constructors and zero initialization must establish each clause. A field
store must immediately preserve all clauses that mention that field. For
example, reset a count before shrinking capacity. Whole-value copies
preserve validity. A function may assume valid arguments and rely on
validity after a call, not on unchanged field values.

Direct tracks unsigned intervals, local aliases and guards. It discards
path facts across calls, writes and loops, so valid programs can fail.
The check assumes typed storage and valid lifetimes. It rejects unsupported
aliases such as references to invariant fields, `ref-window` exposure and
byte reinterpretation. Use standalone checked structs and local references,
not nested checked objects, arrays of them or enum payloads containing them.

### Sans-I/O

A [pure module](language.md#modules-and-functions) declares its boundary
in the source. Give `check` and `audit` the complete set of providers when
any input declares `(pure)`. Direct resolves imports and specializes calls
before checking each marked module. The same check applies to builds in
all modes and to each selected manifest row. A manifest descriptor cannot
itself declare `(pure)`.

Direct starts from every function in the module, even private and unused
functions. It follows calls through all branches and checks both the
module defining a template and the module instantiating it. A template
needs a concrete instance. Pure code can use explicit storage, arithmetic
and traps. It cannot depend on ambient I/O, raw pointers, heap allocation,
nonzero heap budgets, axioms, trust, unresolved calls or call cycles.
Trace mode cannot instrument a function in this closure. A violation
exits with E056 before cache or image publication.

Declare each aggregate parameter once in `uses`. Write through local
variables or named `write` parameters. Direct checks calls into the
boundary too. A mutable argument must have a known storage root distinct
from every other borrowed root. Different slices of one buffer still
share a root. External callers must provide disjoint mutable storage
and keep borrowed slices alive. This check does not prove termination
or protocol behavior.

`audit` prints a `pure` line per root with the checked functions in
declaration order. These lines are separate from trust and proof status.
For example, audit the [protocol replay](../examples/sans_io/replay.blade)
with its provider:

```sh
build/blade_rel audit examples/sans_io/replay.blade examples/sans_io/rpc.blade
```

[Frames](../src/std/frames.blade) separates a protocol from its
[epoll driver](../src/std/reactor.blade): readiness permits an I/O attempt,
not a guaranteed transfer. Preserve the unread suffix and acknowledge
only bytes actually written. In the separate [io_uring adapter](../src/std/io_uring.blade),
a submitted buffer stays with the kernel until its own completion, not a
cancellation acknowledgment. The adapter waits for all completions before
returning. Kernel behavior and progress remain assumptions.

### Effect specialization

Direct resolves [effects](language.md#effects-and-handlers) by declaration
in the defining module. After generic expansion, it checks which effects
each call requires. It builds a worklist of functions paired with lexical
handler bindings. Two sites can specialize the same function differently.
State values are not part of the key. An implementation resolves calls
in its own module and uses the surrounding bindings, not its own group.
Direct rejects cycles and limits the plan to 4096 declarations and 64
simultaneous state loans.

Each operation becomes a direct call. A stateless binding passes no extra
arguments. A stateful binding threads a writable reference through the
calls that need it. The same root checks apply to hidden references and
explicit arguments. Dispatch needs neither heap storage nor a method
table. A method that only forwards unchanged arguments to a known helper
or a byte I/O builtin can become the call itself, including a literal
file descriptor. A sole-use private callee can share the entry row with
a stateless `main` when their signatures match and no contract or
instrumentation requires a separate entry. The tighter stack limit applies.

Direct checks the specialized calls for purity and constant-time policy.
`--invariants` checks writes through state references. `--nonfunc` charges
inferred method costs at each call, including loop multiplicities, and
uses declared budgets for ordinary callees. The native verifier checks
the emitted frames and calls. Effect builds use the verifier-supported
instruction subset even in Release mode.

Each specialized handle with an aborting method gets a unique tag
(up to 32 per build). Direct propagates possible tags along calls and
removes each tag at its lexical boundary. Only callees with outstanding
exits return a tag in RDX alongside the RAX payload. Zero resumes the
caller. A matching exit unwinds pending operands and jumps to the end
of the subject. Other valid tags return immediately through intermediate
frames. An invalid tag traps before the caller can use the result.
The stack verifier checks both edges. An aborting program also checks
struct invariants even without the command-line flag.

A method with a contract remains a separate procedure. Preflight checks
its copied clauses using the same interval, solver and kernel replay
path as ordinary functions. It checks actual arguments at each operation
site, not when the interface is declared. `audit --status` merges proof
evidence at the operation declaration and reports the number of handlers,
call sites and checked normal exits. No call means no proof of a
precondition. No normal exit means no proof of a postcondition.
`audit --strict` rejects uncovered exported clauses.

Inspect an abstract library without an entry point:

```sh
build/blade_rel audit test/blade/effects_services.blade test/blade/effects_app.blade
```

`audit` prints public effect declarations and function headers. An
`open App.app` line identifies a function that needs handlers. Its header
is not proof of an uninstantiated body or its cost. Manifest providers
must agree on exported interfaces and effect requirements. For builds
with effects, the cache also binds all selected source bytes and the
specialization plan, including the resolved call targets.

### Proof cache

`--cache` writes [cache records](../src/cache.blade) beside each source.
Imports must form an acyclic graph for dependency hashing.

- `.biface` binds the compilation profile, ordered dependency digests,
  headers including private assumptions, and bodies eligible for
  specialization. Templates and pure modules also bind complete bodies.
  The policy digest includes the ordered set of marked roots.
- A manifest key includes the full manifest bytes, path, row index and
  checking options. Inactive provider contents do not affect the key.
  Switching rows can evict the previous pair.
- `.bproof` binds certificates to the interface digest and exact source
  bytes. A different valid key is a miss. Damaged pairs are errors.

A hit supplies evidence, not a verdict. Direct regenerates the conditions
and replays certificates. It still runs all required purity and invariant
checks. See [cache invalidation tests](../test/blade/check_cache.sh).

### Native image audit

`build` runs [TVal](../src/tval.blade) before publishing the executable.
`verify` repeats this check on an image up to 4 MiB. Raw `--mode` builds
do not run it. [Release optimizations](../src/relopt.blade) may use
instructions the verifier cannot decode. Raw compilation success does not
imply verification success.

TVal checks ELF layout, code and the embedded `BLADETV1` function table.
It decodes control flow, checks frame use, stack depths and calls, and
compares stack peaks against declared bounds. Unknown instructions and
unbounded call cycles fail. A stack-fuel guard limits recursive entry by
trapping on exhaustion. It does not prove termination.

For `(meta ct true)` functions, TVal also checks for possible secret flow
to branches, addresses and restricted instructions. It retains public
facts only when supported across incoming paths. Call context matters:
the [closed ChaCha20 harness](../test/blade/ct_verify_chacha20.blade)
supplies evidence for public indices and counters, while the separate
[vector harness](../test/blade/check_chacha20.sh) fails verification with
status 8. Test vectors and trace comparisons cover only the inputs run.

This is a machine policy, not a hardware timing guarantee. Standalone
`verify` checks the image against its embedded policy. It neither
authenticates the image nor matches it to source code.

### Diagnostics

[Diag](../src/diag.blade) renders errors on stderr. For source failures,
look for `--> file:line:column` and the underlined span. Secondary spans
start with `:::`. The [diagnostic tests](../test/blade/check_diagnostics.sh)
compare exit status and stderr from both compilers. Lex, Parse, Check and
TVal supply failure details without doing file I/O themselves.

## Single-module certificate

Use `release` or `dev`, **not** `--mode=release` or `--mode=dev`, to invoke
the smaller translation pipeline. With the [demo](language.md#a-complete-program):

```sh
build/blade_rel release build/demo.blade build/checked build/demo.btv
```

The subset includes unsigned integers, booleans and slices. It permits up
to 1 MiB of source, 64 functions and 256 intermediate instructions per
function. `main` takes no arguments or a `u64` count excluding the program
name.

1. [Check](../src/check.blade) checks types and effects. [Mir](../src/mir.blade)
   lowers the program and [Vcgen](../src/vcgen.blade) generates conditions
   for arithmetic, indexing and supported annotations.
2. [Solver](../src/solver.blade) produces evidence. Kernel checks it before
   [optimization](../src/opt.blade) and [linking](../src/elf64.blade).
3. TVal constructs and replays a translation certificate. Main then writes
   the `BTV1` file and executable. These two writes are not atomic.

`BTV1` records the image and instruction locations. Replay also needs the
intermediate instructions and code generation plans. The file is neither
an input to `verify` nor a source selection manifest.

Both native pipelines trust the frontend, obligation generation, Kernel
and machine models. Replay checks the generated obligations. It cannot
establish that the compiler generated every necessary one.

## Cross-target writers

Both writers take one file of at most 1 MiB. Neither runs the x86-64
image audit or the single-module certificate pipeline.

```sh
build/blade_rel build --target=arm64 test/arm64/hello.blade -o build/hello.arm64
build/blade_rel build --target=wasm32 test/wasm32_native/fib.blade -o build/fib.wasm
```

### Portable effects

For a [closed effect module](language.md#effects-and-handlers), Main
passes the input bytes to Direct. Direct checks the specialized functions,
including operation contracts, state access, invariants and step budgets.
It discards the temporary native code. Both targets consume the same
checked tree with private procedure names and lexical exit tags. They
never retry a rejected module as ordinary target source.

A state loan costs one address. Stateless handlers pass no extra argument.
Only private functions that can escape return two i32 values, payload
then tag (`w0` and `w1` on ARM64). The tag is checked before using the
payload. A branch to the matching answer block discards the rest of the
subject, including partially evaluated operands. Other exits propagate
immediately. No guest heap, extra memory page or host call is needed.

Both targets check `stack` on the emitted acyclic call graph. For Wasm,
count four bytes per parameter, local and live operand. At a call, keep
only the caller's operands below the arguments and add the callee peak.
This counts abstract values, not an engine's host stack. For ARM64, add
the aligned frame, the actual operand spill at each call and the callee
peak. Each function needs enough space for its most expensive path.
[Target tests](../test/blade/check_effects.sh) check each exact limit
and one byte less, execute the ELF in the simulator and run the Wasm
module in V8 when Node is available.

### Wasm32

[Wasm32](../src/wasm32.blade) emits an import-free module with up to 64
named functions and 127 live i32 slots per function, including parameters
and temporaries. Use `u32` and `bool` scalars, explicit `u8` casts and
`unit` for no result. `(meta linear-memory true)` enables additional memory
operations and stack-only i64, f32 and v128 values, not general locals of
those types.

- A `u8` or `u32` slice normally takes one i32 byte address. The caller
  supplies its extent. `(meta checked-slices true)` adds an i32 element
  count after each address and enables `len`. Functions check complete
  extents against the initial two pages (131,072 bytes), even after growth.
  Each `at` and `put` checks the unsigned index before scaling. Failure
  traps. Raw memory operations bypass slice checks.
- In checked mode, an optional u32 table starts at zero. Read-only byte
  strings follow in source order without terminators. The word-padded data
  segment is at most 65,536 bytes. Keep writable buffers disjoint from it.
- A `(ref T)` takes one i32 byte address. The whole record must fit in the
  initial memory. Use alignment 1 or 4 and ordered, nonoverlapping, naturally
  aligned `u8` or `u32` fields. Calls require the same named type. Nested
  fields, by-value aggregates, local arrays and slice results are
  unsupported. Only the checked effect path accepts struct invariants.

See [slices](../test/wasm32_native/slices.blade), [records](../test/wasm32_native/records.blade)
and [V8 tests](../test/wasm32_native/check.mjs). The [native validator](../test/wasm32_native/check_pure.sh)
checks structure and compares bytes across compiler stages without running
WebAssembly.

### ARM64

[ARM64](../src/arm64.blade) encodes an explicit `(meta arm64 ...)`
[instruction list](../test/arm64/hello.blade) or lowers a Core module with
one export, `run`. The latter uses Wasm32's internal stack instructions,
not a Wasm runtime. The default ELF entry is a callable function.

Pass offsets from a caller-supplied linear memory base. Scalars and record
references take one word. Slices use the same address or address/count
convention as Wasm32. `run` returns one i32 in `w0`.

| `run` arguments | Argument registers | Memory base |
| --- | --- | --- |
| Three words | `w0` through `w2` | `x3` |
| Two checked slices | `w0` through `w3` | `x4` |

The checked ABI requires at least 131,072 bytes of word-aligned memory.
Entry initializes static data on each call. Keep buffers clear of it.
Extent and index checks follow Wasm32. Record references must also meet
alignment requirements. Failure executes `BRK #1`. Internal calls accept
up to eight argument words. Ordinary calls return i32 or unit. Leaves support eight
operand slots and callers twelve. Floating-point and vector values must
stay in the first eight. See [slices](../test/arm64/slices.blade) and
[records](../test/arm64/records.blade).

### ARM64 Linux filters

`(meta arm64-linux true)` selects a standalone stdin-to-stdout process.
An [optional byte string](../test/arm64/filter.blade) can follow `true`.
Startup maps 128 KiB and initializes this layout once:

| Byte offset | Contents |
| ---: | --- |
| 0 | Optional word table and static strings, up to 16 KiB |
| 16384 | Little-endian u32 length and up to 16380 string bytes |
| 32768 | Input, up to 32768 bytes |
| 65536 | Output, up to 65536 bytes |

For each nonempty read, startup calls `run(32768, count, 65536)`. Checked
filters use byte slices. A checked mutable output receives a fourth word
for its capacity, 65536. Return the number of bytes to write. Startup
retries short writes and exits 0 at EOF or 65 on mapping failure, I/O
error or oversized output. These are native accesses, not sandboxed Wasm.

The [simulator](../test/arm64/sim.blade) translates the ELF on x86-64.
Use `--linux` for [portable filters](../examples/README.md#portable-block-filters).
Callable mode rejects syscalls. Feed it six little-endian u32 words (three
arguments, input byte count, result offset, result byte count) then input
bytes for the first address. With `--slices`, append the second element
count as a seventh word before the input. A checked bounds or alignment
trap returns 67. See [the test driver](../test/arm64/check.sh).

## Independent tests and measurements

Run from the repository root after [bootstrap](../README.md#build-and-run).

```sh
./bench/profile_size.sh
./bench/scoreboard.sh --samples 3 --json
./bench/run_native.sh --trials 1
```

- [profile_size.sh](../bench/profile_size.sh) reproduces both images before
  labeling their largest functions. `FILE --all` lists all IDs in declaration
  order. The ELF table has no names. Stack bounds are declarations.
- [scoreboard.sh](../bench/scoreboard.sh) boots from seeds in a private
  directory and compares each timed self-build byte for byte. Add `--cache`
  for a warm Release rebuild or `--native` for workload timings.
- [run_native.sh](../bench/run_native.sh) uses raw Release and checks each
  checksum. Each trial runs a warmup and five timed runs. Add `--compare-c`
  for the [GCC -O3 reference](../bench/ref_c/). Timing scripts pin to the
  first allowed CPU when `taskset` permits.

Optional host checks use additional tools:

- `python3 test/run_all.py --quick --json` runs [independent suites](../test/run_all.py)
  with Python 3.10 or later, Make, GCC, Clang, binutils and sanitizer runtimes.
  Run `python3 test/test_asm0_gas.py` separately for GNU assembler comparisons.
- `make -C test/wasm32_native bench` uses Node.js, Clang and a WebAssembly
  linker. The [harness](../test/wasm32_native/canonical.mjs) compares compiler
  stages, executes workloads in V8 and checks outputs and module sizes.
