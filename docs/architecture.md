# Compiler architecture

## From hex seeds to a fixed point

[bootstrap.sh](../bootstrap.sh) needs no installed compiler. The two seed
sizes below count decoded executable bytes, not the text in the hex files.

1. The shell decodes [hex0](../seed/hex0.hex) into 257 bytes. `hex0` reads
   [asm0](../seed/asm0.hex) to produce a 1,318-byte assembler.
2. `asm0` assembles [lisp0.asm](../lisp/lisp0.asm) into the 7,999-byte Lisp0
   interpreter. Lisp0 runs [boot.lisp](../boot/boot.lisp) to compile the 19
   top-level `src/*.blade` modules into `blade0`. The boot compiler erases
   proof annotations. It does not verify them.
3. Every subsequent stage compiles the same ordered list of Blade modules.
   [The standard library](../src/std/) is a separate input, not part of this
   self-compile.

| Mode | Builds | Required byte equality |
| --- | --- | --- |
| Dev | `blade0 → blade1 → blade2` | `blade1 = blade2` |
| Release | `blade0 → blade_rel0 → blade_rel2` and `blade1 → blade_rel` | `blade_rel0 = blade_rel2 = blade_rel` |

The driver starts the first Dev and Release builds in parallel. It runs each
first image's `verify` command on itself while the next images compile. The
extra Release build from Dev checks that the result does not depend on which
of those compilers produced it. Success means the audits and comparisons
passed for these inputs. A compiler that reproduces its own bug can reach a
fixed point. The seed code, host and compiler implementations remain trusted.

The two seeds total 1,575 bytes.
They depend on Linux x86-64 static process entry, including initially zero
RDX for `hex0`'s buffer size. `test/blade/check_verify_seed.sh` replays both
seeds and checks their output, stack use and condition flag reads. Assembling
`lisp0` uses 48 bytes of stack. The all-path bound is 56 bytes, including
failure inside the operand parser. `make -C test/elf_audit check` checks
this bound against a native run and pins both images by digest.

The 7,999-byte Lisp0 image uses short jumps for nearby labels. A line
such as `db 0x75 db 238  # rel8 jne install_dispatch` encodes a signed
displacement from the end of that instruction (238 means -18). Run
`test/blade/check_verify_seed.sh` after moving code. It labels each site
and prepends a checker that compares the opcode and displacement with
addresses resolved by `asm0`. If the target no longer fits, use the
ordinary symbolic jump. The dispatch table always uses near jumps.

## Compact S1

The [S1 grammar](../grammar/blade.ebnf) describes the source syntax. The
[Core grammar](../grammar/blade_core.ebnf) excludes vector types. Neither
specifies which programs a backend can compile. [Lex](../src/lex.blade)
combines an opening parenthesis and its head into a single token.
[Parse](../src/parse.blade) uses LL(1) tables to produce a preorder tree.

- Put all axioms immediately after `(import ...)`. Even a metadata declaration
  ends the axiom section. Axioms describe assumptions, not proved results.
- Omitted `(uses)` means no declared capabilities. The default heap bound is
  zero. The stack and step bounds are required. In a `spec`, omitting
  `(requires true)` leaves the precondition unrestricted. An `ensures` clause
  is still required. Constant-time checking is opt-in with `(meta ct true)`.
- A dotted atom can name a field such as `a.used` or an enum tag such as
  `Result.Ok`. A field can be assigned to, but a tag cannot. The explicit forms
  `(field a used)` and `(tag Result Ok)` remain available. A declared name
  containing a dot is not automatically a projection.
- A struct can put `(inv ...)` after its layout and before its fields. In
  [Arena](../src/arena.blade), `(inv (<= self.used (len self.data)))` refers
  to the struct through `self`. The audit checks field names and retains the
  invariant. Its presence does not prove preservation by every write.

`blade_rel fmt FILE` prints canonical source with one blank line before each
declaration and function body, and after each `for` or `while` loop followed
by another statement in the same body. It does not rewrite files in place.
`check` and `core` check Core syntax, not types or proofs. `audit` accepts full
S1. It requires a `spec` on every exported function and rejects some vacuous
contracts. It prints a compact view of exports, axioms and transitive trust
dependencies. Private assumptions can appear through imports. A missing
dependency is reported as external.

[check.sh](../check.sh) checks `src/` by default. It compares each file with
its formatted bytes, compares Dev and Release audits, and rejects duplicate
modules or undeclared external imports. Use `--external NAME` for an intended
external dependency. Use `--full` for full S1 instead of Core. To inspect
all function headers, including private ones, the compiler contract tests
use [Fmt.audit](../src/fmt.blade), not the compact public view.

### Contract proof status

```sh
build/blade_rel audit --status test/blade/audit_proved.blade test/multimodule/checked.blade
build/blade_rel audit --strict grammar/examples/quicksort.blade
```

Both commands apply the usual source audit checks, then run Direct's
[preflight](../src/direct.blade) on the supplied files. They report each
public and private clause once. For example, the first command reports
`ensures [proved] (== result 9)`. The second reports
`ensures [unproved] (sorted a)`. Only `--strict` exits 6 for unproved
exported `requires`, `ensures` or struct `inv` clauses. It prints the report
before exiting. A failed verification condition stops either command without
a report, just as it stops compilation.

- `[proved]` means that the kernel replayed every generated obligation for
  that expression, including each part of an `and`. A skipped check at any
  observed site or no checks at all means `[unproved]`.
- `requires` covers calls observed in these files, not future clients. The
  assumptions used to analyze the function body do not count as calls.
  `ensures` covers the returns Direct checks, including implicit fallthrough.
  Loop `invariant` clauses need an entry check and all applicable back-edge
  checks in a closed loop. They are internal, not exported obligations.
- Struct `inv` clauses get a field-name check, not a preservation proof.
  Uninterpreted predicates and proof hints do not supply evidence.
- Explicit `stack`, `heap` and `steps` bounds are separate. They appear as
  `[unproved]` and do not affect `--strict`. This source audit does not emit
  an ELF for TVal or run `--nonfunc`. It is not a build or a type check.

`check.sh` compares the two native compilers' reports and prints their totals
on stderr, keeping the compact trust view on stdout. `proved_clauses` and
`unproved_clauses` count explicit logical clauses, including private and loop
clauses. `unproved_export_clauses` is the subset that fails `--strict`.
`unproved_bounds` counts explicit resource bounds separately.

## Native x86-64 interfaces

[Main](../src/main.blade) chooses the pipeline by command syntax. The number
of files does not select the verifier.

| Command after `blade_rel` | Result |
| --- | --- |
| `build MODULE... -o ELF` | Native Release build gated on machine-code audit |
| `--mode=dev MODULE... -o ELF` or `--mode=release MODULE... -o ELF` | Direct compilation without the final audit gate |
| `--mode=trace MODULE... -o ELF` | Direct compilation with selected trace events on stderr |
| `verify ELF` | Standalone audit of a supported native image |
| `dev INPUT ELF MANIFEST` or `release INPUT ELF MANIFEST` | Single-module translation with certificate replay |

### Direct compilation

[Direct](../src/direct.blade) resolves modules, checks layouts, types and
recursive type positivity, and emits a stack-ABI ELF. Supply every imported
module and one exported `main` with no parameters and a `u64` result. The
bootstrap uses `--mode` and performs separate audits. The native benchmarks
use raw Release output. [Release optimizations](../src/relopt.blade) can use
instructions outside the audit decoder's subset. A successful `--mode` build
therefore need not pass `verify`.

Direct checks selected arithmetic and field extents. Its contract checker
handles a restricted unsigned interval fragment, including literal bounds,
index preconditions and some affine results. It checks supported calls,
returns and loop obligations. It does not prove arbitrary predicates. For a
guarded index it checks the emitted comparison and trap path before assuming
that the index is in range on fall-through. A failing guard exits with status
255. Checking the guard does not prove that it will never fire.

After checking the actual arguments against a callee's preconditions,
Direct can use its verified postconditions even across modules. For example,
[the facade](../test/multimodule/facade.blade) indexes a slice using the
[helper](../test/multimodule/bounds.blade) that guarantees
`(< result (len s))`. The guarantee applies to that slice, not to any slice
with the same interval of possible lengths.

Direct publishes result bounds only for strict contracts after checking all
returns, including fall-through. It intersects unsigned result comparisons
against literals, parameters or their lengths, including comparisons joined
by `and`. It can keep one symbolic upper bound against an unshifted parameter
or its length. Ground-only checks, opaque predicates and circular dependencies
do not supply postconditions.

Two optional flags precede the input files:

- `--nonfunc` checks a restricted cost and termination model. It counts
  cumulative mapping requests and structural steps, including declared
  callee costs. Unsupported costs or rankings fail this check. These are not
  measurements of resident memory or elapsed time.
- `--cache` uses [interface and proof records](../src/cache.blade) beside the
  source files. Interface hashes include dependency digests and headers,
  including private assumptions. A proof hit supplies a certificate, not a
  verdict. The compiler regenerates the condition and replays the certificate.
  Corrupt records are errors, not cache misses.

### Native audit

[TVal](../src/tval.blade) checks the supported ELF layout, code and embedded
`BLADETV1` function table. It decodes control flow and checks frame use,
stack depths, calls and declared stack bounds. Unsupported instructions and
unbounded call cycles are rejected. A stack-fuel guard bounds recursive
entry by trapping on exhaustion. It is not a termination proof.

For functions marked `ct`, the decoder also tracks possible secret flow to
branches, addresses and restricted instructions. This is a machine policy,
not a hardware timing guarantee. Trace comparisons cover only the inputs
run. Standalone `verify` checks the image and its embedded policy, not a
correspondence to a supplied source program. It does not authenticate the
image or validate other architectures.

### Single-module certificate

This interface accepts a smaller subset with unsigned integers, booleans
and slices. It limits source to 1 MiB, functions to 64 and intermediate
instructions to 256 per function. `main` accepts no arguments or a `u64`
argument count excluding the program name. With the [README example](../README.md#compile-a-program):

```sh
build/blade_rel release build/demo.blade build/checked build/demo.btv
```

[Check](../src/check.blade) checks types and effects. [Mir](../src/mir.blade)
lowers the program. [Vcgen](../src/vcgen.blade) generates conditions for
arithmetic, indexing and supported annotations. After optimization and
linking, TVal constructs and replays a translation certificate before Main
writes the ELF and `BTV1` manifest. The manifest records the image and
instruction locations. Replay also needs the intermediate instructions and
code generation plans. It is not the input to `verify`.

Both pipelines rely on [Kernel](../src/kernel.blade) to check certificates
for the proof obligations they generate. A failed proof or replay stops
compilation. This does not check that every necessary obligation was
generated. The frontend, obligation generation, kernel and machine models
are part of the trust boundary.

## Cross-target writers

These commands take one source file and use neither the x86-64 audit nor
the single-module certificate pipeline.

```sh
build/blade_rel build --target=arm64 test/arm64/hello.blade -o build/hello.arm64
build/blade_rel build --target=wasm32 test/wasm32_native/fib.blade -o build/fib.wasm
```

- [ARM64](../src/arm64.blade) accepts explicit instructions in `(meta arm64 ...)`
  or a module exporting one three-argument `run` function. The latter uses the
  Wasm32 frontend below. The default ELF entry is callable, not process startup.
  Pass the three arguments in `w0..w2` and the linear-memory base in `x3`. The
  result is in `w0`. The caller supplies valid buffers and scratch space.
  The backend ranks locals by use and nesting depth, keeps expression operands
  in registers and saves live values across nested calls.
- [Wasm32](../src/wasm32.blade) emits freestanding WebAssembly for a subset
  with i32 operations and named calls. Slice parameters are byte addresses.
  The host supplies sufficient disjoint storage. `(meta linear-memory true)`
  enables additional memory operations and stack-only i64, f32 and v128
  values. Memory bounds are not individual slice bounds.

### AArch64 Linux filters

For a standalone stdin-to-stdout filter, add `(meta arm64-linux true)` to a
`(meta linear-memory true)` module with a three-argument `run` export.
The [example](../test/arm64/filter.blade) also supplies an optional byte
string after `true`. The startup code maps 128 KiB and initializes it once:

| Byte offset | Contents |
| ---: | --- |
| 0 | Optional word table, up to 16 KiB |
| 16384 | Little-endian u32 string length followed by up to 16380 bytes |
| 32768 | Input chunk, up to 32768 bytes |
| 65536 | Output space, up to 65536 bytes |

For each nonempty read the entry calls `run(32768, count, 65536)`. Return the
number of bytes to write. Chunk boundaries depend on the input stream.
Startup retries short writes and exits with status 0 at EOF or 65 on an I/O
error, mapping failure or oversized result. These are native accesses, not
sandboxed Wasm. The program must respect the layout and buffer extents.

```sh
build/blade_rel build --target=arm64 test/arm64/filter.blade -o build/filter
build/blade_rel --mode=dev test/arm64/sim.blade -o build/sim
build/sim build/filter build/filter.host --linux
printf 'Hello!\n' | build/filter.host
```

The [translator](../test/arm64/sim.blade) decodes the ELF independently on
x86-64. Its normal callable mode rejects system calls. `--linux` emulates one
fixed anonymous mapping and permits only bounded stdin reads, stdout writes
and process exit. It limits writes to 4096 bytes to exercise the retry loop
and exits with 66 on runtime checks, distinct from the filter error code.
The [ARM64 tests](../test/arm64/check.sh) count dynamic
AArch64 instructions for all eight callable workloads. Code sizes exclude
the ELF header and trailing literal pool.

## Independent tests

The native test runner needs neither Python nor a C compiler. Separate host
oracles compare results against other implementations. The optional
[test runner](../test/run_all.py) uses Python 3, Make, GCC, Clang, binutils
and sanitizer runtimes. Its JSON output lists the suites actually run.
The native benchmark comparison uses [reference C](../bench/ref_c/) only
when `--compare-c` is requested.

`make -C test/wasm32_native bench` uses Node.js, Clang and a WebAssembly
linker. The [harness](../test/wasm32_native/canonical.mjs) compares bytes
from three Blade compiler stages, runs dedicated WebAssembly kernels in V8
and checks full workload outputs. With Clang 21, all eight Blade modules
were smaller than the corresponding stripped `-Oz` reference modules
(4,700 versus 6,629 bytes total). This compares module size, not speed or
coverage of the native language.
