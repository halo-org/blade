# Compiler architecture

## From hex seeds to a fixed point

Seed bytes: hex0 257 + asm0 1,283 = 1,540. Lisp0: 7,425 bytes.

[bootstrap.sh](../bootstrap.sh) needs no installed compiler. The sizes
count executable bytes, not the text in the hex and assembly files.

1. The shell decodes [hex0](../seed/hex0.hex). `hex0` reads
   [asm0](../seed/asm0.hex) to produce the assembler.
2. `asm0` assembles [lisp0.asm](../lisp/lisp0.asm) into the Lisp0
   interpreter. Lisp0 runs [boot.lisp](../boot/boot.lisp) to compile the 20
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

The seeds depend on Linux x86-64 static process entry, including initially
zero RDX for `hex0`'s buffer size. `test/blade/check_verify_seed.sh` replays both
seeds and checks their output, stack use and condition flag reads. Assembling
`lisp0` uses 48 bytes of stack. The all-path bound is 56 bytes, including
failure inside the operand parser. `make -C test/elf_audit check` checks
this bound against a native run and pins both images by digest.

The Lisp0 image uses short jumps for nearby labels. A line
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
- Use `(cond (on test body) ... fallback)` for a chain of boolean tests.
  The first true test selects its body. The final `(body ...)` is required.
- Use `(match expr (case Empty (body ...)) (case Value x (body ...)))`
  to inspect an enum. The scrutinee runs once. Cover each variant exactly
  once and bind a name for each payload. The name is local to that case.
  An invalid runtime tag traps rather than selecting an arbitrary case.
  Both statements expand to ordinary branches before resource checks.
  See [the executable example](../test/blade/decisions.blade).
- A struct can put `(inv ...)` after its layout and before its fields. In
  [Arena](../src/arena.blade), `(inv (<= self.used (len self.data)))` refers
  to the struct through `self`. The audit checks field names and retains the
  invariant. Use [Direct's preservation check](#struct-invariants) to prove it.

`blade_rel fmt FILE` prints canonical source with one blank line before each
declaration and function body, and after each `for` or `while` loop followed
by another statement in the same body. It does not rewrite files in place.
`check` and `core` check Core syntax, not types or proofs. `audit` accepts full
S1. It requires a `spec` on every exported function and rejects some vacuous
contracts. It prints a compact view of exports, axioms and transitive trust
dependencies. Private assumptions can appear through imports. A missing
dependency is reported as external.

With no source paths, [check.sh](../check.sh) checks `src/` and compares the
size lines here and in the README with the built executables. For both
default and explicit source paths, it compares each file with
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
  An unsigned `result` bound against a literal can be proved independently of
  an opaque sibling clause. An unproved sibling never becomes a call fact.
- Loop `invariant` clauses are internal. Direct checks entry and applicable
  back edges of closed loops. For an abstract `(for i 0 n ...)` with a
  stable unsigned local `n`, it can also prove exactly `(<= i n)`. The kernel
  checks the initial value, preservation and increment safety under `i < n`.
  Assignment, reference escape or shadowing of either name rules out this
  induction. With ordered literal endpoints Direct also checks that adding
  the start to the iteration count cannot overflow. Inside the loop the
  cursor then ranges from the start up to, but not including, the limit.
  This does not prove unrelated properties of the loop body.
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

### Structured diagnostics

[Diag](../src/diag.blade) renders compiler and verifier diagnostics to
stderr with zero heap allocation. Every diagnostic reports an exit-aligned
error code (`error[E001]` through `error[E056]`), the primary source
location (`file:line:col`), a source excerpt with caret underline, optional
secondary context spans (`:::`), and actionable notes or help. When an
identifier, struct field, enum variant, keyword, or imported module name is
not found, a bounded Levenshtein matcher (`edit-distance <= 2`) suggests the
closest in-scope candidate.

The pure analysis and verification modules stay free of Linux I/O and do not
import `Diag`:

- [Lex](../src/lex.blade) exports `token-label` for readable token names.
- [Parse](../src/parse.blade) exports `parse-diagnose`, which reports the
  failing token index, enclosing form open token, and expected token set.
- [Check](../src/check.blade) exports `check-diagnose`, which reports the
  failing node index, failure category, and declared versus required budgets
  for the single-module certified pipeline.
- [TVal](../src/tval.blade) exports `audit-diagnose`, which reports the
  failing check, function index, code range, or declared versus measured
  stack peak for ELF verification.

[Main](../src/main.blade) and [Direct](../src/direct.blade) call these pure
diagnostic functions only after a check fails, so successful compilations
pay no diagnostic formatting cost. Direct records per-file byte spans in
`Driver.files`, allowing semantic, contract, generic, proof, budget,
sans-I/O, manifest, and native audit failures to map back to the exact
source file and declaration across multi-module builds. Dev (`blade1`) and
Release (`blade_rel`) emit byte-identical diagnostics for every error path.

## Native x86-64 interfaces

[Main](../src/main.blade) chooses the pipeline by command syntax. The number
of files does not select the verifier. Direct compilation accepts up to 62
explicit input files without flags. Each optional flag takes one input slot. The
combined source must be smaller than 2 MiB. `verify` rejects images over
4 MiB.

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

For native builds, put these optional flags before or after `build` or
`--mode=...`. Use each flag at most once, before the first input file:

- `--invariants` checks struct invariants without requiring cost bounds to be
  provable.
- `--nonfunc` checks struct invariants and a restricted cost and termination
  model. It counts cumulative mapping requests and structural steps,
  including declared callee costs. Unsupported costs or rankings fail this
  check. These are not measurements of resident memory or elapsed time.
- `--cache` uses [interface and proof records](../src/cache.blade) beside the
  source files (`.biface` and `.bproof`). Interface hashes include
  dependency digests and headers, including private assumptions. A proof
  hit supplies a certificate, not a verdict. The compiler regenerates the
  condition and replays the certificate. Corrupt records are errors, not
  cache misses.

#### Checking a sans-I/O boundary

Pass `--sans-io Module` after the native build command or after `audit`
(and its optional `--status` or `--strict`), before source files or
`--manifest`. For example, run the [framed RPC](../examples/sans_io/rpc.blade)
against a [deterministic driver](../examples/sans_io/replay.blade):

```sh
build/blade_rel build --sans-io Rpc --nonfunc --invariants examples/sans_io/*.blade -o build/rpc
build/blade1 verify build/rpc
build/blade_rel audit --sans-io Replay examples/sans_io/*.blade
build/rpc
```

Direct checks every concrete function in the named module, including
private functions, and follows resolved calls through all branches after
specialization. Checking `Rpc` leaves the caller free to do I/O. Checking
`Replay` includes both modules. Audit lists the checked functions on a
`sans-io` line separate from declared trust. Each selected manifest row
must pass. The cache key includes the policy, root name and complete
module bodies. A cache hit does not skip the check.

The policy admits pure primitives, explicit storage and traps. It rejects
ambient operations, tracing, nonzero heap budgets, axioms in participating
modules, reachable trust, unknown calls and call cycles. A policy failure
exits with status 56 before publication. Declare aggregate arguments in
`uses`. Write through a local variable or a named `write` parameter, not
through a computed alias. Distinct argument roots are not a runtime test
for overlapping memory. Callers must provide disjoint mutable storage and
respect slice lifetimes. The check does not prove termination, successful
I/O, or the opaque protocol postcondition. It does not apply to boot.

#### Function instances

Use a named instance to call a template. Supply type names first, then
function names in `needs` order. There is no inferred argument, global
operation search or runtime function table.

```text
(fn earlier (generic T (needs lt (params (x T) (y T)) bool))
  (params (a T) (b T)) bool
  (bounds (stack 256) (steps 128))
  (body (return (lt a b))))

(fn less32 (params (a u32) (b u32)) bool
  (bounds (stack 32) (steps 16))
  (body (return (< a b))))

(instance earlier32 earlier u32 less32)
```

Direct resolves free names in the defining module and actuals in the
instantiating module. An exported template can use a private generic
helper whose formals match a subset of its own by name and kind. Each
consumer reuses private helper instances. Direct self-calls target the
same instance. Cycles through other instances or operation arguments
are errors. Expansion shares the 262,143 usable nodes and 4,096
declaration slots with the input. Boot and other backends reject these
forms.

Function type arguments are unsigned integers or records whose fields
are primitive scalars or fixed arrays of primitive scalars. Operations
take those values or booleans by value and can also return
`unit`. Their signatures must match exactly. The read-only check follows
calls and rejects effects other than `read`, mutation, references and
unknown primitives. A `ct` instance requires `ct` operations.

Each instance enters the ordinary checks with unchanged contracts and
limits. Use `build --nonfunc` to check costs and gate native publication.
`audit --status` distinguishes unverified templates from concrete
clauses. A comparator signature does not prove a strict weak order.
With templates, `--cache` hashes complete module bodies and the ordered
requests, including private functions in the import closure. This can
invalidate more clients than the ordinary opaque-body policy.

[The collection fixture](../test/blade/generics_fn.blade) uses a 64-cell
ring, a bounded recursive sort and lower-bound search for `u32`, `u64`
and `Item`. [The test](../test/blade/check_generics_fn.sh) formats the
corresponding concrete functions, compares line counts and requires
byte-identical Dev and Release images in each generic/concrete pair.

#### Generic records and enums

Name each concrete type before using it. A template has no layout or
runtime value. An instance is a nominal declaration, not an alias for
another instance with the same arguments.

```lisp
(struct Pair (generic L R) (left L) (right R))
(enum Option (generic T) u8 (None 0) (Some 1 T))
(instance Frame Pair u16 u64)
(instance Event Option Frame)
```

Construct a value with `(Event.Some (Frame 7 42))`. Use `Event.Some` and
`Event.None` in `case`, `is` and `payload` as well. Qualifying variants with
the instance name lets several versions of `Option` coexist. An enum
template must have at least one payload variant. Type arguments are
scalar types or named records. There are no implicit instantiations or
operation arguments on data templates.

Generic records omit the layout and offsets. Direct aligns each field
in declaration order, then rounds the total size up to the largest
field alignment. Arrays inherit element alignment and slices align to
eight bytes. `Frame` has offsets 0 and 8, size 16 and alignment 8. Use
`audit --status` to inspect the generated declarations and enum sizes.
Forward references between instances are valid. Inline cycles, fields
outside the payload layout subset and records over 65,536 bytes fail.
Generated tokens, including offsets and qualified names, share the
ordinary node and source limits.

The [ring fixture](../test/blade/generic_types_run.blade) passes both a
concrete record and an element type to a generic function. Instances
keep their `inv` clauses. As with written layouts, `--invariants` and
`--nonfunc` check writes and reject invariant-bearing enum payloads.
Boot rejects data templates even when no instance is requested.

#### Payload enums

[Wire](../test/blade/rich_protocol.blade) represents a protocol state as
an idle marker, a pending request header or a reply slice. Construct a
state with `(Idle)`, `(Waiting header)` or `(Reply bytes)`. Test it with
`(is state Waiting)`. The expression `(payload state Waiting)` yields a
`Header` or exits with status 255 if the tag differs. A unit variant has no
payload to extract. Importing an exported payload enum brings its variant
constructors into scope. Use distinct constructor names across such enums.

Direct and boot store the `u8`, `u16` or `u32` tag at offset zero. The shared
payload starts at the largest alignment of the tag and its payloads. Add
the largest payload size and round up to that same alignment to get the
array stride. For example, a `u8` tag with a `u64` payload occupies 16 bytes,
with the payload at offset 8. An enum with only tags needs no payload area.

Payloads can be booleans, integers, `f32`, structs, fixed arrays or slices.
Use the declared type or an in-range integer literal. Constructors copy
structs and arrays inline. A slice copies only its address and length, so
its backing storage must outlive every use. A mutable slice can supply a
read-only slice, not the reverse. Both `--invariants` and `--nonfunc` reject
payloads that directly carry an invariant-bearing struct or use one as an
array or slice element. Neither mode assumes an invariant after extraction.

Run [the enum suite](../test/blade/check_rich_enums.sh) to check the ABI
and wrong-tag trap. It executes the boot image directly and runs both
native verifiers on the Dev, Release and audited protocol images. The
boot image does not carry Direct's audit metadata.

#### Conditional compilation

Use an [S1 manifest](conditional_compilation_rfc.md) in place of the file
list. The manifest describes rows of target, mode, CPU features and flags.
It is not the translation certificate written by the single-module driver.

```sh
m=test/conditional/platforms.blade
build/blade_rel check --manifest "$m" --all-targets
build/blade_rel audit --status --manifest "$m" --row web
build/blade_rel build --manifest "$m" --row native -o build/portable
```

[Manifest](../src/manifest.blade) validates every predicate on the parsed
metadata tree. Each predicate yields a bit mask of matching rows. For a
single row, Direct opens only the matching files, in declaration order.
Each module name has at most one provider and every import needs one.
Selection happens before symbol interning, entry point selection, trust
analysis and cache lookup. A manifest cache key also binds the complete
manifest bytes, path, row index and checking options.

Unlike plain syntax checking, manifest inspection runs Direct's checks on
the selected modules without publishing code. Each row gets a fresh name
and proof context. Use `--all-targets` to check coverage and compare public
headers. Single-row success says nothing about inactive providers.
ARM64 and Wasm rows support source inspection only. Native manifest builds
require Linux x86-64. See the [selection rules](conditional_compilation_rfc.md#selection-rules)
for limits and the distinction between inspection and backend validation.

#### Struct invariants

Direct checks the whole input, including functions that `main` never calls.
To check the allocator and a small client without the separate cost model:

```sh
build/blade_rel --mode=release --invariants src/arena.blade \
    test/blade/nonfunc/arena.blade -o build/arena
build/arena
```

Each clause compares unsigned fields, integer literals or lengths of slice
fields with `==`, `!=`, `<`, `<=`, `>` or `>=`. Use `self.count` or
`(field self count)`. Multiple clauses and `and` require all comparisons.
Unsupported clauses fail the check. Without either flag, Direct checks the
field names but does not require a preservation proof.

Constructors and zero initialization must establish every clause. A field
store must immediately preserve each clause that mentions that field. For
example, reset a pool's count to zero **before** shrinking its capacity.
Whole-value copies preserve validity. Every function may therefore assume
valid struct arguments, including references, and rely on validity after a
call. The check does not infer that a call left a field unchanged.

Direct tracks unsigned intervals, local aliases and simple guards. For
example, `i < capacity` permits storing `i + 1`, and `n <= capacity - start`
permits `start + n` only when `start <= capacity` is also established. Direct
projects these bounds into interval obligations for kernel replay. Calls,
stores and loop boundaries discard path facts. The pass runs even on a
proof cache hit. It may reject valid programs when it loses a needed bound.

The check assumes well-typed storage and valid lifetimes. It is not a
memory safety proof. It rejects unsupported routes to mutable storage,
including taking a reference to an invariant field, exposing a checked
object through `ref-window`, or reinterpreting bytes as checked objects.
Aggregate arguments use a pointer ABI, so the check also rejects replacing
a slice parameter that could refer to a caller's descriptor. Use standalone
structs and local references, not nested checked objects, arrays of them
or functions returning references to them.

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

[The native CT tests](../test/blade/check_ct_verify.sh) verify Dev and
Release images of `ct`, `sha256` and `hmac` with their dependencies.
`chacha20` passes with a [closed harness](../test/blade/ct_verify_chacha20.blade)
that calls all six APIs with public indices and initial counters. The
verifier infers these facts from the calls. It rejects an uncalled
`chacha20-xor` whose counter has no such evidence. In both modes, `verify` also
rejects the separate RFC 8439 vector harness with status 8. Passing its
vectors and trace comparisons does not certify that image.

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

These commands take one source file of at most 1 MiB. Neither uses the
x86-64 audit or the single-module certificate pipeline.

```sh
build/blade_rel build --target=arm64 test/arm64/hello.blade -o build/hello.arm64
build/blade_rel build --target=wasm32 test/wasm32_native/fib.blade -o build/fib.wasm
```

[Wasm32](../src/wasm32.blade) emits a freestanding module with no imports.
A source file can define up to 64 named functions and export several of
them. Each function has at most 127 live i32 slots, including parameters
and temporaries. Scalars are u32 or bool, with explicit u8 casts and
unit results. `(meta linear-memory true)` enables additional memory
operations and stack-only i64, f32 and v128 values. There are no general
64-bit, signed or floating-point locals or enum tags.

A slice of u8 or u32 normally takes one i32 byte address. The caller
supplies its extent. To use `len` and enforce element bounds, put
`(meta checked-slices true)` at module scope. In this ABI every slice
argument takes two consecutive i32 values: the byte address and the
element count. Each function checks the entire extent against the initial
two memory pages (131,072 bytes), even after memory growth. Each `at` and
`put` checks the unsigned index before scaling it. Invalid accesses trap.
A mutable slice can be passed to a read-only parameter, not vice versa.

In checked mode, byte strings are read-only byte slices. The optional
constant u32 array starts at address zero. Decoded strings follow in
source order without terminators. The data segment is padded to a word
and limited to 65,536 bytes. The host must keep writable buffers disjoint
from static data. Raw linear-memory operations do not check slice bounds.

A `(ref T)` parameter takes one i32 byte address. The complete struct must
fit in the initial memory. Layouts have alignment 1 or 4 and ordered,
nonoverlapping u8 or u32 fields at naturally aligned offsets. Access a
field as `p.x` or `(field p x)`. Calls require the same named struct, not
just a matching layout. Nested fields, struct invariants, by-value
aggregates, local arrays and slice results are not supported.

See [slices](../test/wasm32_native/slices.blade),
[records](../test/wasm32_native/records.blade) and their
[V8 tests](../test/wasm32_native/check.mjs).
The [native validator](../test/wasm32_native/check_pure.sh) checks module
structure and compares bytes across three compiler stages. It does not
run WebAssembly.

[ARM64](../src/arm64.blade) accepts an explicit instruction list under
`(meta arm64 ...)` or a Core module with one export named `run`. The first form
encodes instructions and optional bytes or words into a Linux ELF. The
second lowers the in-process Wasm32 stack instructions directly to AArch64.
No Wasm runtime is linked. The default ELF entry is a callable function.

### AArch64 Core calling convention

Pass byte offsets relative to a caller-supplied linear memory base. The
result is one i32 in `w0`. Each scalar or struct reference uses one word.
With `(meta checked-slices true)`, each slice uses two words, a byte offset
and an element count. Otherwise a slice uses only its byte offset.

| `run` arguments | Argument registers | Memory base |
| --- | --- | --- |
| Three words (for example, a checked slice and a record reference) | `w0` through `w2` | `x3` |
| Two checked slices | `w0` through `w3` | `x4` |

The checked ABI requires at least 131,072 bytes of word-aligned memory.
The optional u32 table and decoded byte strings occupy at most the first
65,536 bytes. The entry code initializes this data on each invocation.
Keep caller buffers disjoint from it. Slice extents, element indices and
record extents use the same checks as Wasm32. A record reference must
also meet its declared alignment. A failed check executes `BRK #1`.
Raw linear-memory operations still rely on caller preconditions.

Internal calls accept up to eight argument words and return one i32 or
unit. The backend keeps operands in registers and saves live values across
calls. It supports eight operand slots in leaves and twelve in callers,
with floating-point and vector values restricted to the first eight.
See the [byte slice](../test/arm64/slices.blade),
[word slice](../test/arm64/words.blade) and
[record](../test/arm64/records.blade) examples.

### AArch64 Linux filters

For a standalone stdin-to-stdout filter, add `(meta arm64-linux true)`.
The [raw memory example](../test/arm64/filter.blade) also supplies an
optional byte string after `true`. The startup code maps 128 KiB of linear
memory and initializes it once:

| Byte offset | Contents |
| ---: | --- |
| 0 | Optional word table and static strings, up to 16 KiB combined |
| 16384 | Little-endian u32 string length followed by up to 16380 bytes |
| 32768 | Input chunk, up to 32768 bytes |
| 65536 | Output space, up to 65536 bytes |

For each nonempty read the entry calls `run(32768, count, 65536)`. A checked
input slice receives the byte offset and count. A checked output slice
must be mutable and receives a fourth word, its 65,536-byte capacity.
Checked filter slices must have byte elements. Return the number
of bytes to write. Chunk boundaries depend on the input stream. Startup
retries short writes and exits with status 0 at EOF or 65 on an I/O error,
mapping failure or oversized result. These are native accesses, not
sandboxed Wasm. The program must respect the layout and buffer extents.

```sh
build/blade_rel build --target=arm64 test/arm64/filter.blade -o build/filter
build/blade_rel --mode=dev test/arm64/sim.blade -o build/sim
build/sim build/filter build/filter.host --linux
printf 'Hello!\n' | build/filter.host
```

The [translator](../test/arm64/sim.blade) decodes the ELF independently on
x86-64. Callable mode rejects system calls. Feed it six little-endian u32
words (three argument words, input byte count, result address, result byte
count) followed by the bytes to place at the first address. For two checked
slices use `--slices` and append the second element count as a seventh word
before the input bytes. The simulator returns 67 for a checked bounds or
alignment trap. `--linux` emulates one
fixed anonymous mapping and permits only bounded stdin reads, stdout writes
and process exit. It limits writes to 4096 bytes to exercise the retry loop
and exits with 66 on runtime checks, distinct from the filter error code.
The [ARM64 tests](../test/arm64/check.sh) count dynamic
AArch64 instructions for all eight callable workloads. Code sizes exclude
the ELF header and trailing literal pool.

## Independent tests

The native test runner needs neither Python nor a C compiler. Separate host
oracles compare results against other implementations. The optional
[test runner](../test/run_all.py) uses Python 3.10 or later, Make, GCC,
Clang, binutils and sanitizer runtimes. Its JSON output lists the suites
actually run. Run `python3 test/test_asm0_gas.py` separately to compare
the assembler and its instruction encodings against GNU `as`.
The native benchmark comparison uses [reference C](../bench/ref_c/) only
when `--compare-c` is requested.

`make -C test/wasm32_native bench` uses Node.js, Clang and a WebAssembly
linker. The [harness](../test/wasm32_native/canonical.mjs) compares bytes
from three Blade compiler stages, runs dedicated WebAssembly kernels in V8
and checks full workload outputs. With Clang 21, all eight Blade modules
were smaller than the corresponding stripped `-Oz` reference modules
(4,381 versus 6,629 bytes total). This compares module size, not speed or
coverage of the native language.
