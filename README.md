# Blade

Blade is a statically typed systems Lisp for x86-64 Linux. Its compiler,
written in Blade, checks contracts, resource limits and machine code.
It produces standalone executables without a C toolchain, external linker
or garbage collector.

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
[host tests](test/runner/host.blade) connect it to memory buffers instead
to simulate short reads and failed writes.

Here is how `count` detects the start of a word:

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

`(!= b 32)` asks whether byte `b` differs from a space. `let` names a value.
`set!` updates a variable or field. `u64` converts true to one and false to
zero, so `c.words` increases only on entering a word. Passing `c` by reference
preserves `c.inside` across reads. A word spanning two buffers counts once.

Use `(mut name)` when you plan to change a local or its fields. A `type`
initializer gives the storage type; omit the value to zero-initialize
storage where allowed. For example, given `(struct Row (count u64))`:

```lisp
(let (mut rows) (type (array Row 8)))
(let (mut i) 0)
(set! (at rows i count) 42)
(let first (type u64 (at rows i count)))
(set! i (+ i 1))
```

`(at rows i count)` selects the field of the indexed row directly. An
immutable binding can still hold an exclusive loan: writing through it
changes the borrowed storage, not the binding.

Use `(ref Item)` for shared access and `(mut-ref Item)` for exclusive
access in native code. The [meter client](examples/meter/main.blade)
reads the count before each tick. The shared loan ends before `tick`
borrows the same meter for writing.

```lisp
(let (mut meter) (type Meter (empty-meter)))
(for i 0 100
  (body
    (assert (== (value (ref meter)) i))
    (assert (tick (mut-ref meter)))))
```

A parameter's type supplies the access mode. Use `(slice T)` or `(ref T)`
for shared reads and `(mut-slice T)` or `(mut-ref T)` for exclusive writes.
Keep other capabilities in `uses`. For example, a function that takes
`(dst (mut-slice u8))` and uses `Console` needs only `(uses Console)`;
the compiler checks writes to `dst` without a separate `(write dst)`.

The compiler checks these loans through their last use, including uses on
loop back edges. Shared loans can overlap. An exclusive loan needs separate
storage, distinct fields or provably separate ranges. Unknown overlap is an
error. Do not store or return an exclusive loan. The checks emit no runtime
code. A legacy `(ref T)` parameter with an explicit `(uses (write ...))`
row still permits writes but does not by itself prove disjointness.

A function declares parameters and a result type. It can also declare effects
(`uses`) and resource limits (`bounds`). Its last expression gives the result.
`return` exits early.

In native code, `if`, `cond` and `match` can also supply a value inside a
larger expression. Only the selected branch runs. Use `body` for several
steps; its last expression supplies the branch value.

```lisp
(let sign (if negative 1 0))
(let width (cond (on (< n 128) 1) (on (< n 16384) 2) 3))
(let value (match option (case Empty 0) (case (Full x) x)))
(set! (at buffer i) value)
(advance cursor)
```

Name every variant once. A payload arm binds its value only on a match.
Use `set!` for both local assignment and indexed stores. A call such as
`(advance cursor)` can stand on its own when it returns `unit`. Discard a
non-unit result explicitly with `(let _ (write 1 bytes))`. Use simple
names for locals and parameters: `cursor.offset` selects a field.

### Unpack a record

In native functions, use the same pattern in a `let`, a parameter or a
variant payload. For `(struct Pair (x u64) (y u64))`:

```lisp
(let (a b) (Pair 20 22))
(fn sum (params ((a b) Pair)) u64 (body (+ a b)))
(match option (case Empty 0) (case (Full (a b)) (+ a b)))
```

Give one binding per field in declaration order. Skip a field with `_` or
use `(mut name)` to change a local copy. Patterns nest: `((a _) (_ b))`
selects the first and last values from a record of two pairs. The compiler
evaluates the source once and uses ordinary field reads, not a new tuple.
Outside the defining module, the struct must declare `(open-record)`.

### Name a local comparison

A local `fn` names a scalar expression. The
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

### Compute a constant during compilation

In a native module, put `(comptime expression)` in a typed constant
initializer. For example, generate a table once instead of filling it at
startup:

```lisp
(const Answer u64 (comptime (+ 20 22)))
(const Squares (array u8 8)
  (comptime
    (body
      (let (mut table) (type (array u8 8)))
      (for i 0 (len table)
        (body (set! (at table i) (u8 (* i i)))))
      table)))
```

Read an entry with `(at Squares 7)`. It yields 49. The compiler emits the
same immutable data as `(items 0 1 4 9 16 25 36 49)`. Use `blade audit` to
see the values of exported constants.

Use booleans, unsigned integers, fixed arrays of unsigned integers and
previously computed scalar constants. A helper must have scalar arguments
and result, no effects, attributes or proof clauses, and no recursion.
You can mutate private locals, branch and use `for`. The compiler checks
calls even in skipped branches. It never runs host code or reads files on
behalf of the expression.

Each module gets 1,048,576 steps, 256 active frames, 1 MiB of evaluator
storage and 64 KiB of results. Validation, expression visits, calls and
loop iterations consume steps. Zeroing arrays and copying results also
cost one step per byte. A trap, unsupported operation or exceeded limit
stops compilation, even for an unused constant.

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

A named `(by ...)` hint does not prove a contract. The compiler, standard
library and examples only use `(by trust ...)` to name declared Linux syscall
assumptions. Use `audit --status` to distinguish replayed proofs from claims
that still need a test or a proof.

Builds do not cache by default. For acyclic imports, add `--cache=DIR` to
write one `.biface` and `.bproof` pair per module in an existing directory.
The compiler never chooses a cache path beside a source file.

**Repeated builds.** For an editor or build worker, keep the compiler open
and send one `(build)` line per request. For example:

```sh
printf '(build)\n(build)\n(quit)\n' | build/blade_rel session src/*.blade -o build/next
```

The first reply is `(ok rebuilt)`. After an edit the compiler reuses
unchanged syntax trees, rebinds names and regenerates the machine code.
It checks proofs again for every changed module and its direct and
indirect importers. For other modules it can replay in-memory proof
certificates through the kernel instead of repeating solver search.
If every file has exactly the same bytes, the reply is `(ok unchanged)`.
Both paths recheck the machine code and write the ELF from memory before
replying. Neither reads the old output or writes cache files.

Keep the file list, output and flags fixed for the process. Use explicit
files, optionally preceded by `--nonfunc` or `--invariants`, not `--std`,
`--manifest` or `--cache=DIR`. Send `(quit)` or close stdin to stop. An
error ends the session with a nonzero exit status. A `(restart)` reply
means the request did not run to completion: start a new process and
resend it. The step budget allows seven rebuilds, including the first,
when the compiler does not need an extra native check, a fallback build
or stack inference. Those operations and unchanged requests also consume
part of the budget.

**Resources.** `audit` leaves bounds unproved. `build --nonfunc` checks stack,
heap and steps, rejecting unknown costs. Heap counts bytes requested, not
live storage. Steps count work, including calls, not time. This build also
checks struct invariants like the [meter's limit](examples/meter/meter.blade)
of 100 ticks.

Omit `bounds` on a native function to infer all three limits. This enables
resource checks for the whole build. Explicit limits are ceilings. For
example, `(bounds (stack 64) (steps 100))` allows no heap allocation.

`cost` runs the same checks as `build --nonfunc` without writing an executable.
Each S-expression identifies a function and its machine-code frame. Follow
`via` to find the largest contributing calls. `repeat` includes enclosing loops.
`charged` counts a callee's declared limits when present. `inferred` uses its
body instead. The check uses `charged` to compute the remaining `spare`.

**Machine code.** Native `build` checks control flow, calls and stack use.
`verify` repeats those checks without source. For `(ct)` functions,
it looks for branches and addresses that depend on secrets. It does not
measure timing or prove that the executable matches its source.

Put `(ct)` after the function result type, before `uses` or `bounds`.
Only `(intrinsic NAME)` may follow it as a second attribute. A function
can instead declare `(stack-fuel N)`, with `N` from 1 to 4. Module options
such as `(checked-slices)` and `(arm64-linux "prefix")` are declarations.
Manifests use `(rows ...)` and `(source App "app.blade" true)`. The compiler
still checks the older `meta` syntax; do not mix both styles on a function.

Use `blade build --certificate=PATH FILE -o ELF` for a translation
certificate on a single module in the native subset. This and the ARM64
and Wasm32 targets require explicit bounds.

`blade trace [FLAGS] INPUTS -o ELF` adds diagnostic instrumentation.
Use it for testing, not as a verified build.

## Test what the contract leaves open

**Mutation testing** changes one expression or statement at a time.
`./test/mutation/check.sh build` reports which changes the compiler, proofs
or tests catch. A surviving change can reveal a missing test.

Run `./test.sh --mutations` for the parallel library campaigns. The runner
reports failed behavioral tests, unproved contracts and rejected builds
separately. It also reports `reduced_test_killed` for boundary probes that
need a smaller model or access to an internal operation. For example, the
write probe limits a transfer to 20 bytes, writes one byte per attempt and
checks that a zero-byte result stops retries. The original must pass the
same probe. Only the exact edits justified in
`test/mutation/equivalent.cases` may survive.

Expensive campaigns use a subset of the ordinary test vectors. The full
suite still runs all vectors against the unmodified library. For edits
that can stall SHA-512 or force millions of PBKDF rounds, the runner
builds and verifies the full mutant but executes only the reduced model.
Checks of private loop counts, scratch clearing and simulated socket
errors also count as reduced tests, not public API failures.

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

For ByteRing and BTree, use `./test.sh --witness` to search for a short
sequence that distinguishes a mutant from the original. To select a mutation
or replay its witness, use its number from `mutate --list` and a hex seed:

```sh
./test.sh --witness bytering 55
./test.sh --witness bytering 55 --replay 2
./test.sh --witness btree 201
```

The fast check runs seed zero. For survivors, the search tries seeds
1 through 1024 for ByteRing or 1 through 256 for BTree. It shrinks a
mismatch against the executable model until no single action can be
removed. It replays the same actions on the original and reports all three
values at the first differing observation. For example, seed 2 gives
`push 1 push 0 read 2` for ByteRing mutation 55. The mutant reads 1 twice
instead of 1 then 0. A trap is not a witness. A search without a witness
does not prove equivalence. A single-mutation command exits nonzero if it
finds no witness.

The [ordered collection tests](test/property/ordered.blade) swap in a
partitioned insertion sort and a B-tree with different search and range
algorithms. The public contracts and resource limits stay fixed. The sort
model checks duplicates and uses original indices as explicit tie-breakers;
it does not assume that quicksort is stable. To replay an exact input:

```sh
build/blade_rel build --nonfunc --std test/property/ordered.blade -o build/ordered
build/ordered --hex 7f5b
```

Each byte represents one sort key and one B-tree action. The low five
bits give the key. A set high bit removes it; otherwise the upper bits
give the value to insert. Use `--hex -` for an empty input.

**Deterministic simulation testing (DST)** uses a seed to reproduce event
order, timing and faults. Run `./test.sh --dst`. Seed 32
exposes an injected bug in a [replicated log](test/blade/simulation/dst_test.blade):
a restart loses acknowledged data. The test reduces the failing sequence
from 38 turns to 8 and replays it. Run [`./test/blade/dst.sh`](test/blade/dst.sh)
to measure simulation steps per second.

## Work with modules

Run `build/blade_rel --help` for all commands. Use `fmt` to print canonical
source. Never redirect it over the input. `check` checks syntax and purity.
Pure code can update buffers but cannot perform external I/O. A native
program must export one `main` taking no arguments and returning `u64`.

`inspect` prints one S-expression per module without resolving imports or
proving contracts. To query a declaration, name it as `Module.name` and
supply its imports. Put `--std` before the files to resolve missing imports
from the [catalog](src/std/catalog). `--std-dir DIR` uses `DIR/catalog`
instead, with no fallback. Catalog paths are relative to that directory.

```sh
build/blade_rel inspect --callers App.count --std examples/wc.blade
build/blade_rel inspect --why-unproved App.app --std-dir src/std examples/wc.blade
build/blade_rel inspect --affected App.count --std=LinuxHost examples/wc.blade
build/blade_rel inspect --why-slow App.app --std=LinuxHost examples/wc.blade
```

The first query prints `(callers App.count App.count-input)`. Direct callers
include constant initializers evaluated at compile time. Query a generic
function to see calls to its specializations.

The second reports `open-effect` because `Console` has no handler here. Use
`--std=LinuxHost` to include the handler. For a `disjoint` requirement,
`needs-mut-ref` means a write through a shared reference does not prove
exclusive access. `--effects` shows declared capabilities and inferred
reads and writes for the function and its reachable callees.

Use `--affected Module` to follow imports back to dependent modules.
`--affected Module.name` accepts a function, generic function or constant.
It follows calls and constant uses back through private helpers to exports.
For changes to a type, query its module instead. Results include the target
module and follow input order.

`--why-slow` requires a complete program. It checks the same native image
as `build` without writing it. It shows why a compact image was ruled out
or rejected, then lists the function's native frames, stack peaks, SIMD
paths and source loops. A guarded path depends on CPU features at run time.
Trip counts describe literal ranges, not observed execution counts.

`--describe` shows a function's contract or a constant's evaluated value.
Exporting a struct does not expose its fields or constructor. Put
`(open-record)` after the struct name to allow direct access, as in
[FramePlan](src/std/encoding/frames.blade).

Import [Seq](src/std/collections/seq.blade) to specialize a loop with a
scalar function. For example, `(count-if xs (fn ((x u8)) (> x cutoff)))`
captures the threshold without a runtime callback. The [sequence
example](test/blade/stdlib/std_seq.blade) shows how to combine a map and a
fold in one pass. Run `blade audit --status --std` on the caller to see
which contracts the compiler proved for each specialization.

`sort-by` takes at most 256 elements. Its predicate returns true when the
left element belongs **after** the right. The other operations take at most
65,536 elements. Give `map-into` and `filter-into` a separate output buffer
at least as long as the input. Both return the number of elements written.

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

Seed bytes: hex0 257 + asm0 1,268 = 1,525. Lisp0: 6,907 bytes.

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
