# Blade

Blade is a statically typed systems Lisp for x86-64 Linux. Its compiler
is written in Blade. It produces standalone executables without a C
toolchain, external linker or garbage collector. You can check function
contracts and resource limits, then verify the machine code without the
source.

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

The examples below are fragments. Run `./test.sh --cli` to compile and
exercise them together.

Each file defines one module. [wc.blade](examples/wc.blade) exports `app`
and imports `Host`. The declaration `(uses Console)` requests console
access. `--std=LinuxHost` supplies `main` and connects the console to Linux.
The [host tests](test/runner/host.blade) connect it to memory buffers
instead to simulate short reads and failed writes.

The operation comes first, then its arguments. For example, `(!= b 32)`
asks whether byte `b` differs from a space. Here `count` detects the start
of a word. The loop visits indices from zero up to but not including `size`.
Its `invariant` states a condition that must hold on every pass.

```lisp
(for i 0 size
  (invariant (<= i size))
  (body
    (let b (at data i))
    (set! c.lines (+ c.lines (u64 (== b 10))))
    (let inside (and (!= b 32) (or (< b 9) (> b 13))))
    (set! c.words (+ c.words (u64 (and inside (not c.inside)))))
    (set! c.inside inside)))
```

`let` names a value. `set!` updates a variable or field. `u64` converts
true to one and false to zero, so `c.words` increases only on entering a
word. Passing `c` by reference preserves `c.inside` across reads. A word
spanning two buffers counts once.

### Bind and update values

Use `(mut name)` to change a local or its fields. `type` specifies the
storage type. Omit the initial value for zeroed storage where allowed.
For example, given `(struct Row (count u64))`:

```lisp
(let (mut rows) (type (array Row 8)))
(let (mut i) 0)
(set! (at rows i count) 42)
(let first (type u64 (at rows i count)))
(set! i (+ i 1))
```

`(at rows i count)` selects the field of the indexed row directly.

### Borrow storage

A loan lets a function use storage owned by its caller. Use `(ref T)` or
`(slice T)` for shared reads and `(mut-ref T)` or `(mut-slice T)` for
exclusive writes. In the [meter client](examples/meter/main.blade), the
shared loan ends before `tick` borrows the same meter for writing.

```lisp
(let (mut meter) (type Meter (empty-meter)))
(for i 0 100
  (body
    (assert (== (value (ref meter)) i))
    (assert (tick (mut-ref meter)))))
```

An immutable binding can hold an exclusive loan. Writing through it changes
the borrowed storage, not the binding. The parameter type supplies the
access mode. For example, a function that writes to `(dst (mut-slice u8))`
and uses `Console` needs only `(uses Console)`, not a separate `(write dst)`.

The compiler checks loans through their last use, including uses in the
next loop iteration. Shared loans may overlap. For exclusive access, use
separate storage, distinct fields or provably separate ranges. Unknown
overlap is an error. Do not store or return an exclusive loan. These checks
emit no runtime code. An explicit `(uses (write c))` allows writes through
`(c (ref Counts))` in the word counter but does not prove exclusive access.

### Choose a value

A function declares parameters and a result type. It can also declare effects
(`uses`) and resource limits (`bounds`). Its last expression gives the result.
`return` exits early.

In native code, `if`, `cond` and `match` can supply a value inside a larger
expression. Only the selected branch runs. Use `body` for several steps.
Its last expression supplies the branch value.

```lisp
(let sign (if negative 1 0))
(let width (cond (on (< n 128) 1) (on (< n 16384) 2) 3))
(let value (match option (case Empty 0) (case (Full x) x)))
(set! (at buffer i) value)
(advance cursor)
```

Each variant must be covered exactly once. `Full` carries a value that
`match` binds to `x` only when selected. To group variants without payloads,
write `(case (or Add Sub Mul) true)`. A final `(case _ false)` covers all
remaining variants, including those with payloads. Omit the wildcard if
the other cases already cover the enum.

A call like `(advance cursor)` can stand on its own
when it returns `unit`. Discard a non-unit result explicitly with
`(let _ (write 1 bytes))`. Use simple names for locals and parameters:
`cursor.offset` selects a field.

### Unpack a record

Use the same pattern in a `let`, a parameter or a variant. For example:

```lisp
(struct Pair (x u64) (y u64))
(enum MaybePair u8 (Missing 0) (Present 1 Pair))

(fn sum (params ((a b) Pair)) u64 (body (+ a b)))

(fn total (params (option MaybePair)) u64
  (body
    (let (x y) (Pair 20 22))
    (match option (case Missing (+ x y)) (case (Present (a b)) (+ a b)))))
```

Bind fields in declaration order. Skip a field with `_` or use `(mut name)`
to change a local copy. Patterns nest: `((a _) (_ b))` selects the first
and last values from a record of two pairs. The compiler evaluates the
source once. To unpack a record outside its module, the defining module
must declare it with `(open-record)`.

### Name a local comparison

A local `fn` names a pure expression. The
[status board](examples/status_app/status.blade) uses one predicate to check two
pairs of timestamps:

```lisp
(fn regressed ((earlier u64) (later u64)) (> earlier later))
(when
  (or (regressed first second) (or (regressed second third) (> third 0xffffffff)))
  (body
    (return 0)))
```

The compiler substitutes these comparisons at their call sites. The
[status tests](test/runner/status_app.blade) check that the executable is
byte-for-byte identical to one built with the comparisons written out.

You can also pass a local function or an anonymous function as a static
argument. Import `Seq` to search the rows from the earlier example. The
compiler infers the type of `r` from `rows` and the operation signature
in `find-index`:

```lisp
(let target (u64 42))
(let found (find-index rows (fn (r) (== r.count target))))
```

To give the type explicitly, write `(fn ((r Row)) (== r.count target))`.
Both forms expand at compile time. Use `if`, `cond`, `match` or a `body`
with immutable `let` bindings, and call pure helpers. Operations can read
records, shared references and slices. They can capture immutable scalar,
record and slice values. Use a typed binding if the compiler cannot infer a
capture's type. You cannot store a function or return it as a value.

### Compute a constant during compilation

Use `(comptime expression)` in a typed constant to generate a table during
compilation instead of filling it at startup:

```lisp
(const Answer u64 (comptime (+ 20 22)))
(const Squares (array u8 8)
  (comptime
    (body
      (let (mut table) (type (array u8 8)))
      (for i 0 (len table)
        (body (set! (at table i) (u8 (* i i)))))
      table)))

(enum Phase u8 (Idle 0) (Ready 1))
(struct Slot (code u16) (state Phase))

(fn make-slot (params (i u64)) Slot
  (body
    (let (mut r) (Slot 0 Phase.Idle))
    (when (> i 0)
      (body (set! r.code (u16 (* i 42))) (set! r.state Phase.Ready)))
    r))

(const Slots (array Slot 2)
  (comptime
    (body
      (let (mut rows) (type (array Slot 2)))
      (for i 0 (len rows) (body (set! (at rows i) (make-slot i))))
      rows)))
```

Read an entry with `(at Squares 7)`. It yields 49. The compiler emits the
same immutable data as `(items 0 1 4 9 16 25 36 49)`. The `audit` command
shows the values of exported constants.

Each slot stores a 16-bit value and an enum. Read the second value with
`(at Slots 1 code)`. It yields 42. The compiler uses the runtime
layout, including enum tags, payload alignment and zero-filled padding.
For exported records, payload enums and record arrays, `audit` prints the
little-endian bytes. Here it shows `(bytes-le 0 0 0 0 42 0 1 0)`.

Use booleans, unsigned integers, records and enums. Fixed arrays can hold
unsigned integers, records or enums. You can also refer to earlier folded
constants. Omit an initializer only when zero is valid for every field,
including enum tags. Helpers take and return values by copy. They can use
local mutation, `for`, `if`, `cond`
and `match`. References, slices, record invariants, effects, attributes,
proof clauses and recursion are not supported. The compiler checks calls
in skipped branches but evaluates only the selected branch. It never runs
host code or reads files on behalf of the expression.

Each module gets 1,048,576 steps, 256 active frames, 1 MiB of working
storage and 64 KiB of results. Validation, expressions, calls and loop
iterations consume steps. Zeroing storage and copying aggregate values
or results cost one step per byte. Traps, unsupported operations and
exceeded limits stop compilation, even for unused constants.

## What the checks establish

```sh
build/blade_rel audit --strict --std=LinuxHost examples/wc.blade
build/blade_rel audit --strict --nonfunc --std=LinuxHost examples/wc.blade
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

A proof hint alone does not prove a contract. The standard library uses
`(by trust ...)` to name declared Linux system call assumptions.

**Repeated builds.** Builds do not cache by default. With no import cycles,
`--cache=DIR` writes a `.biface` and `.bproof` pair per module to an existing
directory. For an editor or build worker, keep the compiler open instead
and send one `(build)` line per request:

```sh
printf '(build)\n(build)\n(quit)\n' | build/blade_rel session src/*.blade -o build/next
```

The replies are `(ok rebuilt)` and `(ok unchanged)`. If every input byte is
unchanged, the compiler reuses the image. Otherwise it reuses unchanged
syntax trees and can keep the symbol index for leading unchanged files.
An edit invalidates proofs in the changed module and all direct and
indirect importers. For other modules the compiler can replay saved
proof certificates instead of searching for proofs again.

For the wide native profile, the compiler can also keep unlinked code
for leading modules with valid proofs. It emits the rest, resolves calls
again and checks the final machine code. Put frequently edited modules
last when practical. Profile changes, whole-program checks and full
buffers can require more work. Even an unchanged request checks the
machine code and writes the executable from memory. The compiler never
reads the old output or writes cache files.

Keep file names, output and flags fixed. Use explicit files with optional
`--nonfunc` or `--invariants`, not `--std`, `--manifest` or `--cache=DIR`.
The compiler reuses fixed buffers. The step budget covers one request,
not the lifetime of the process. There is no request limit. Send `(quit)`
or close stdin to stop. An error ends the session with a nonzero exit
status.

**Resources.** `build --nonfunc` checks stack, heap and steps, rejecting
unknown costs. Heap counts bytes requested, not live storage. Steps count
work, including calls, not time. This build also
checks struct invariants like the [meter's limit](examples/meter/meter.blade)
of 100 ticks.

To check bounds alongside contracts, use `audit --status --nonfunc` or
`audit --strict --nonfunc`. Both run the same checks as `build --nonfunc`
without writing an executable. Supply a complete native program with an
exported `main`. A failed resource check stops the audit before it prints
a report.

The report marks checked limits `[proved]` and counts them in `proved_bounds`,
separately from functional clauses. For generated effect handlers, the
compiler infers heap and step costs instead of checking the inherited
limits. These limits stay `[unproved]`. Without `--nonfunc`,
all bounds stay `[unproved]`.

Omit `bounds` on a native function to infer all three limits. This enables
resource checks for the whole build. Explicit limits are ceilings. For
example, `(bounds (stack 64) (steps 100))` allows no heap allocation.

`cost` runs the same checks as `build --nonfunc` without writing an executable.
Each S-expression identifies a function and its machine-code frame. Follow
`via` to find the largest contributing calls. `repeat` includes enclosing loops.
`charged` counts a callee's declared limits when present. `inferred` uses its
body instead. The check uses `charged` to compute the remaining `spare`.

**Machine code.** A normal native `build` checks control flow, calls and stack use.
`verify` repeats those checks without source. For `(ct)` functions,
it looks for branches and addresses that depend on secrets. It does not
measure timing or prove that the executable matches its source.

Put `(ct)` after the function result type, before `uses` or `bounds`.
Only `(intrinsic NAME)` may follow it as a second attribute. A function
can instead declare `(stack-fuel N)`, with `N` from 1 to 4. Module options
like `(checked-slices)` and `(arm64-linux "prefix")` are declarations.
Manifests use `rows` for build choices and `source` for input files.

Use `--certificate=PATH` for one module in the supported native subset.
This produces an executable and a separate translation certificate.
`verify` expects a normal native build, not this output format. Certificates
and the ARM64 and Wasm32 targets require explicit bounds. Use `trace` for
diagnostics, not for a verified build.

```sh
build/blade_rel build --certificate=build/probe.btv test/blade/nonfunc/entry.blade -o build/probe
build/blade_rel trace --std=LinuxHost examples/wc.blade -o build/wc-trace
```

## Test what the contract leaves open

**Mutation testing** changes one expression or statement at a time.
`./test/mutation/check.sh build` reports which changes the compiler, proofs
or tests catch. A surviving change can reveal a missing test.

Run `./test.sh --mutations` for parallel checks of the compiler and
standard library. The runner distinguishes test failures, unproved
contracts and rejected builds. A library change marked `reduced_test_killed`
fails a smaller model or a check of an internal operation. The original
must pass the same check. Only documented exceptions may survive. See the
[library exceptions](test/mutation/equivalent.cases) and
[compiler tests](test/mutation/compiler/).

For costly changes, the runner can build and verify the full program but
run only a reduced test. The full suite still runs all test vectors against
the unmodified library.

For example, replacing `(> b 13)` with `(>= b 13)` still counts `red green`
correctly but treats a carriage return as part of a word.
`printf 'red\rgreen\n' | build/wc` prints `1 2 10`. The changed version prints
`1 1 10`.

To see possible changes without running tests, use
`build/blade_rel mutate examples/wc.blade`. Each record gives a
mutation number, file number, line, column and kind. Numbers start at one.
`--all` adds byte edits. Ranges start at zero and exclude the end byte.
`--index N` prints the formatted module with change `N`, not the other
input files. Keep the same file order when selecting a change.

For ByteRing and BTree, use `./test.sh --witness` to search for a short
sequence that distinguishes a mutant from the original. To select a mutation
or replay its witness, use its number from `mutate` and a hex seed:

```sh
./test.sh --witness bytering 55
./test.sh --witness bytering 55 --replay 2
./test.sh --witness btree 201
```

The fast check runs seed zero. For surviving changes, the search tries
seeds 1 through 1024 for ByteRing or 1 through 256 for BTree. It compares
the changed code with a model and removes actions until no single deletion
preserves the mismatch. It replays the actions on the original and reports
all three values at the first difference. Seed 2 gives `push 1 push 0 read 2`
for ByteRing change 55. The changed code reads 1 twice instead of 1 then 0.
A trap is not a witness. A single-change command exits nonzero if it finds
no witness. That does not prove equivalence.

To check a stateful implementation, see the [bit set example](test/property/model.blade).
`check-model` compares each operation and the resulting state with a pure
model. An E142 diagnostic gives a reduced trace and a hex seed to replay
with `--seed`. No single allowed deletion preserves the failure, but a
shorter trace may exist. `./test.sh` also checks that each [broken
implementation](test/property/negative.cases) fails again on replay.

The [ordered collection tests](test/property/ordered.blade) compare sort
and B-tree operations against simple models. The sort model breaks ties
using original indices rather than assuming a stable sort. Replay up to
64 bytes of input:

```sh
build/blade_rel build --nonfunc --std test/property/ordered.blade -o build/ordered
build/ordered --hex 7f5b
```

Each byte represents one sort key and one B-tree action. The low five
bits give the key. A set high bit removes it. Otherwise the upper bits
give the value to insert. Use `--hex -` for an empty input.

**Deterministic simulation testing (DST)** uses a seed to reproduce event
order, timing and faults. Run `./test.sh --dst`. Seed 32
exposes an injected bug in a [replicated log](test/blade/simulation/dst_test.blade):
a restart loses acknowledged data. The test reduces the failing sequence
from 38 turns to 8 and replays it. Run [`./test/blade/dst.sh`](test/blade/dst.sh)
to measure simulation steps per second.

## Work with modules

Run `build/blade_rel --help` for all commands. Put the command before
its options. Use `fmt` to print canonical source. Never redirect it over
the input. Use `check` for syntax and purity. Pure code can update buffers
but cannot perform external I/O. A native program must export one `main`
taking no arguments and returning `u64`.

To select sources from a manifest, use `--manifest FILE --row NAME`.
Rows can share a target but have different flags or build modes.
Use `--all-rows` instead of `--row NAME` with `check` or `audit` to process
every row in declaration order. With `audit --status --nonfunc` or
`audit --strict --nonfunc`, select one x86-64 Linux release row instead.

`inspect` prints one S-expression per module without resolving imports or
proving contracts. To query a declaration, name it as `Module.name` and
supply its imports. Put `--std` before the files to resolve missing imports
from the [catalog](src/std/catalog). `--std-dir DIR` uses only the catalog
in that directory. Its paths are relative to `DIR`.

```sh
build/blade_rel inspect --callers App.count --std examples/wc.blade
build/blade_rel inspect --why-unproved App.app --std-dir src/std examples/wc.blade
build/blade_rel inspect --affected App.count --std=LinuxHost examples/wc.blade
build/blade_rel inspect --why-slow App.app --std=LinuxHost examples/wc.blade
```

The first query prints `(callers App.count App.count-input)`. Direct callers
include constant initializers evaluated at compile time. Query a generic
function to see calls to its specializations.

The second reports `open-effect` because `Console` has no handler here.
`--std=LinuxHost` includes the handler. For a `disjoint` requirement,
`needs-mut-ref` means a write through a shared reference does not prove
exclusive access. `--effects` shows declared capabilities and inferred
reads and writes for the function and its reachable callees.

Each gap in `--why-unproved` lists the clause kind, reason and expression.
For a conjunction, only the unproved parts appear. For example,
`(ensures (uninterpreted-predicate ready) (ready x))` identifies a
predicate the checker cannot interpret. A missing proof does not mean
the clause is false.

Use `--affected Module` to follow imports back to dependent modules.
`--affected Module.name` accepts a function, generic function or constant.
It follows calls and constant uses back through private helpers to exports.
For changes to a type, query its module instead. Results include the target
module and follow input order.

`--why-slow` requires a complete program. It checks the same native image
as `build` without writing it. It reports the compiler's choice of code,
stack peaks, vector paths and source loops. A guarded path depends on CPU
features at run time.

Each frame reports local stack allocation in `frame-bytes`. The stack
peak also includes calls and temporary pushes. `register-spills` counts
registers saved across call sites. `bounds-checks` counts emitted index
and slice guards that trap on failure. It excludes proved accesses and
branches that only select a fast path.
`loop-depth` gives the maximum nesting of source loops. The counts are
static, not weighted by trips or measured at run time.

`--describe` shows a function's contract or a constant's evaluated value.
Exporting a struct does not expose its fields or constructor. Put
`(open-record)` after the struct name to allow direct access, as in
[FramePlan](src/std/encoding/frames.blade).

Import [Seq](src/std/collections/seq.blade) to specialize a loop with a
pure function. For example, `(count-if xs (fn (x) (> x cutoff)))`
captures the threshold without a runtime callback. The
[sequence example](test/blade/stdlib/std_seq.blade) combines a map and a
fold in one pass. Audit the caller to see which contracts were proved
for each specialization:

```sh
build/blade_rel audit --status --std test/blade/stdlib/std_seq.blade
```

Seq operations take at most 65,536 elements. Give `map-into` and
`filter-into` a separate output buffer at least as long as the input. Both
return the number of elements written. To reduce matches without a buffer,
use `(fold-filter xs initial test combine)`. The
[fused benchmark](test/property/seq_bench.blade) uses
`(filter-map-fold xs initial test transform combine)` to transform only
matching elements and accumulate them in input order.

`find-index` and `rfind-index` return the first and last matching index,
respectively, or `(len xs)` if there is no match. `partition-by` moves
matches to the front in place and returns their count. The order of the
remaining elements is unspecified.

For `sort-by`, `min-index-by` and `max-index-by`, supply a strict ordering
predicate that returns true when the left element belongs **after** the
right. The index operations return the first index on ties and zero for
an empty input. `sort-by` uses in-place introsort with a fixed stack. It
makes O(n log n) comparisons and may reorder equivalent elements.

Diagnostics go to standard error. The [Diag](src/diag.blade) function
`diag-sexp` writes a diagnostic as one S-expression. It encodes bytes outside
printable ASCII, double quotes, backslashes and percent signs as `%hh`.
This is a compiler API, not a command-line flag.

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

Seed bytes: hex0 257 + asm0 1,268 = 1,525. Lisp0: 7,046 bytes.

```sh
./check.sh --built build >build/audit.txt
./test.sh --full
```

`check.sh` checks formatting, imports, seed sizes and agreement between
Dev and Release audits. The full suite rebuilds from the seeds. It needs
standard shell utilities and `/proc`. Expect diagnostics from deliberate
failures and a final `PASS`.

[Blade fixtures](test/blade/) are grouped by what they test. For example,
[language fixtures](test/blade/language/) exercise syntax and types. The
[runner](test/runner/) builds these programs and checks the results.

After bootstrap, compile the native runner to rerun a single
[library](test/runner/library.cases), [cryptography](test/runner/crypto.cases),
[system](test/runner/system.cases), [language](test/runner/language.cases)
or [optimizer](test/runner/optimizer.cases) suite. Pass its name (the first
column) and a new scratch directory. The [proof replay](test/proof/),
[diagnostics](test/runner/diagnostics.cases) and
[CLI exit checks](test/runner/cli.errors) use the same runner:

```sh
build/blade_rel build src/lex.blade src/parse.blade src/std/encoding/io.blade \
  src/std/system/fd_io.blade test/blade/support.blade test/runner/*.blade -o build/runner
build/runner proof build/proof-run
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
