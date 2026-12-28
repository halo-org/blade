# Blade

Blade is a statically typed systems Lisp for x86-64 Linux. Its compiler is
written in Blade and builds standalone executables without a C toolchain,
external linker or garbage collector. You can check contracts and resource
limits at build time and repeat the machine-code checks without the source.

## Build a word counter

Start at the root of a trusted checkout on a filesystem that allows execution.
The bootstrap needs only POSIX `/bin/sh`, `mkdir` and `chmod`.

```sh
./bootstrap.sh build
build/blade_rel build --nonfunc --std=LinuxHost examples/wc.blade -o build/wc
printf 'red green\n' | build/wc
build/blade_rel verify build/wc
```

The bootstrap builds the Release compiler, `blade_rel`. The next command
uses it to build [wc.blade](examples/wc.blade) with resource checks enabled.
The counter prints `1 2 10` for one newline, two words and ten bytes.
`verify` checks the executable and exits silently on success. It does not
check the word count.

## Choose an example

Start with the [meter](examples/meter/README.md) to try shared and exclusive
loans without I/O. For a larger program, choose one of these nine services.
Each separates protocol logic from I/O (Sans-I/O). Run it over Linux pipes,
then replay the same logic with an in-memory console and clock. None of the
examples needs a network connection.

| Guide | Try it |
| --- | --- |
| [HTTP status board](examples/status_app/README.md) | Post a message, then read it as JSON and HTML. |
| [RESP key-value service](examples/resp_kv/README.md) | Set and read a key in one stream. |
| [WebSocket relay](examples/ws_relay/README.md) | Echo a message and send a copy to a subscriber. |
| [DNS filter](examples/dns_filter/README.md) | Route the same question differently by client address. |
| [Encrypted echo](examples/noise_chat/README.md) | Exchange four messages and change stream keys halfway through. |
| [Signed audit log](examples/audit_log/README.md) | Reject a whole batch of signed CBOR records on a duplicate. |
| [Replicated key-value store](examples/raft_kv/README.md) | Isolate a Raft leader and replace an uncommitted write. |
| [HTTP audit proxy](examples/http_proxy/README.md) | Check a client address and forward a signed HTTP request. |
| [Rate limiter](examples/rate_limiter/README.md) | Set tenant quotas and replay bursts, clock faults and short writes. |

The [full test suite](test.sh) (`--full`) runs the
[commands in all ten guides](test/runner/example.commands) and checks
the output and exit status.

## Read a Blade program

Each file defines one module. The word counter exports `app` and imports
[Host](src/std/system/host.blade). The declaration `(uses Console)` requests
console access. `--std=LinuxHost` supplies `main` and connects the
console to Linux. The [host tests](test/runner/host.blade) connect it to
memory buffers instead to simulate short reads and failed writes.

A function starts with its name, parameters and result type. For example,
`(fn app () u64 ...)` takes no arguments and returns a `u64`. Write each
parameter as `(name T)`, as in `(fn report ((c (ref Counts))) bool ...)`.
After optional clauses such as `uses` and `bounds`, write the steps directly.
The last expression gives the result. Use `return` to exit early.

The operation comes first, then its arguments. For example, `(!= b 32)`
asks whether byte `b` differs from a space. Here `count` detects the start
of a word. The loop visits indices from zero up to but not including `size`.
Its `invariant` states a condition that must hold on every pass.

```lisp
(for i 0 size
  (invariant (<= i size))
  (let b (at data i))
  (set! c.lines (+ c.lines (u64 (== b 10))))
  (let inside (and (!= b 32) (or (< b 9) (> b 13))))
  (set! c.words (+ c.words (u64 (and inside (not c.inside)))))
  (set! c.inside inside))
```

`let` names a value. `set!` updates a variable or field. `u64` converts
true to one and false to zero, so `c.words` increases only on entering a
word. Passing `c` by reference preserves `c.inside` across reads. A word
spanning two buffers counts once.

Run `./test.sh --cli` to check the [CLI commands](test/runner/readme.commands)
and run the [code snippets together](test/runner/readme.template).

### Update values

Use `mut` to change a local or its fields. `type` specifies the storage type.
Omit the initial value for zeroed storage where allowed. This array holds
eight rows, each with a `u64` field called `count`.

```lisp
(let (mut rows) (type (array Row 8)))
(let (mut i) 0)
(set! (at rows i count) 42)
(let first (type u64 (at rows i count)))
(set! i (+ i 1))
```

`(at rows i count)` selects the field of the indexed row directly.

### Borrow storage

A loan lets a function use storage owned by its caller. Use `ref` or `slice`
for shared reads and `mut-ref` or `mut-slice` for exclusive writes. In the
[meter client](examples/meter/main.blade), the shared loan ends before
`tick` borrows the same meter for writing.

```lisp
(let (mut meter) (type Meter (empty-meter)))
(for i 0 100
  (assert (== (value (ref meter)) i))
  (assert (tick (mut-ref meter))))
```

An exclusive loan grants write access even in an immutable binding.
A write changes the borrowed storage, not the binding. The word counter
passes `(mut-ref counts)` to `count`, which takes an exclusive loan on
the counters.

A handler can pass its state to a `mut-ref` helper if the state is a
mutable local or a `mut-ref` parameter. In the
[status app](examples/status_app/status.blade), `(state times)` lets the
clock handler call `(advance times)`. A `write` row on a `ref` parameter
permits writes but does not prove exclusivity.

The compiler checks loans through their last use, including uses in the
next loop iteration. Shared loans may overlap. For exclusive access, use
separate storage, distinct fields or provably separate ranges. Unknown
overlap is an error. Do not store or return an exclusive loan. These checks
emit no runtime code.

### Buffer a stream

[Buffered](src/std/io/buffered.blade) moves bytes without allocating or
calling the host. Create a `BufferedReader` with `(reader (len input))` or a
`BufferedWriter` with `(writer (len output))`. Use 1 to 4096 bytes per buffer.
Each cursor records the capacity, not the storage. Pass the same buffer on
every call and use `mut-ref` to advance the cursor.

When `buffered-count` is zero, fill the input buffer and pass the byte count
to `commit-input`. With `Console`, `refill` from `BufferedInput` returns a positive
count, zero at EOF or a negative error. Both `read-byte` and `peek-buffered`
return `NoByte` (256) when the requested byte is unavailable. A peek uses an
offset from the next unread byte and does not advance the cursor.

`read-until` copies through the delimiter into a separate destination.
`read-line` uses LF. Check `count` for the number copied and `stop` for the
reason. `ReadStop.Delimiter` includes the delimiter. Otherwise `ReadStop.Full`
means the destination filled and `ReadStop.Empty` means to refill the input.

`write-byte` returns false when full. `write-slice` returns the count accepted.
For `write-u64-dec`, start at offset zero. If `complete` is false, make room
and retry the same value at offset `next`.

With `Console`, pass only `(window output 0 (pending-count (ref w)))` to
`flush` from `BufferedOutput`. It returns the count accepted, stopping on an
error or lack of progress. Pass this count and the whole output buffer to
`consume-output` even on a short write. This keeps just the unsent suffix for
retry. See the [in-memory stream tests](test/property/buffered.blade).

### Choose a value

Like functions, handler operations, `for`, `while`, `when` and `case` take
one or more steps directly. In native code `if`, `cond` and `match` can supply
a value. Only the selected branch runs. Use `(body ...)` to group steps where
one expression is required, such as an arm of `if` or a local function.

```lisp
(let sign (if negative 1 0))
(let width (cond (on (< n 128) 1) (on (< n 16384) 2) 3))
(let value (match option (case (or Empty Pending) 0) (case (Full x) x)))
(set! (at buffer i) value)
(advance cursor)
```

`match` must cover each variant exactly once. Group variants without
payloads using `or`. Here both `Empty` and `Pending` give zero. `Full` carries
a value that the last case binds to `x`. A call like `(advance cursor)` can
stand on its own when it returns `unit`. Otherwise bind the result or
explicitly discard it with `let` and `_`.

### Unpack a record

Use the same pattern in a `let`, a parameter or a variant. A final wildcard
`_` matches all remaining variants, including any with payloads. Omit it if
the other cases already cover the enum.

```lisp
(struct Pair
  (x u64)
  (y u64))

(enum MaybePair u8
  (Missing 0)
  (Present 1 Pair))

(fn sum (((a b) Pair)) u64
  (+ a b))

(fn total ((option MaybePair)) u64
  (let (x y) (Pair 20 22))
  (match option
    (case (Present (a b)) (+ a b))
    (case _ (+ x y))))
```

Bind fields in declaration order. Skip a field with `_` or use `mut` to
change a local copy. Patterns can nest. The compiler evaluates the source
once. To allow direct access from another module, put `(open-record)` after
the struct name as in [FramePlan](src/std/encoding/frames.blade).

### Pass a function at compile time

The [status board](examples/status_app/status.blade) uses a local `fn`
to compare two pairs of timestamps.

```lisp
(fn regressed ((earlier u64) (later u64)) (> earlier later))
(when
  (or (regressed first second) (or (regressed second third) (> third 0xffffffff)))
  (return 0))
```

The [status tests](test/runner/status_app.blade) check that writing out the
comparisons produces an identical executable. You can also pass local or
anonymous functions to generic operations. Here [Seq](src/std/collections/seq.blade)
searches and sorts the rows from the earlier example. The compiler infers
that `r`, `a` and `b` are rows. The first function captures `target`.

```lisp
(let target (u64 42))
(let found (find-index rows (fn (r) (== r.count target))))
(sort-by rows (fn (a b) (> a.count b.count)))
```

`find-index` and `rfind-index` return the first and last matching index,
respectively, or the input length if there is no match. For `sort-by`, give
a strict comparison that tests whether the left element belongs **after**
the right. Here it sorts by ascending count. It uses in-place introsort
with a fixed stack and O(n log n) comparisons in the worst case. It may
reorder equal elements.

`min-index-by` and `max-index-by` take the same comparison. They return the
first index on ties and zero for empty input. `partition-by` moves matches
to the front in place and returns their count.

Functions passed this way must be pure. The compiler expands them at the
call site. They can use `if`, `cond`, `match`, pure helpers and immutable
`let` bindings. They can capture immutable scalars, records and slices.
You cannot store a function or return it as a value.

### Combine sequence operations

`count-if` counts the bytes greater than 98. In a separate loop,
`filter-map-fold` selects those bytes, adds one to each and sums the
results without an intermediate buffer.

```lisp
(let xs "abcd")
(let cutoff (u8 98))
(let matches (count-if xs (fn (x) (> x cutoff))))
(let total
  (filter-map-fold xs (u64 0)
    (fn (x) (> x cutoff))
    (fn (x) (+ x 1))
    (fn (sum x) (+ sum (u64 x)))))
```

The matches are `c` and `d`, so `matches` is 2 and `total` is 100 + 101.
Use `fold-filter` if you need no transformation. Give `map-into` and
`filter-into` a separate output buffer at least as long as the input. Both
return the number of elements written. Seq accepts up to 65,536 elements.

Audit the [sequence example](test/blade/stdlib/std_seq.blade) to see which
contracts the compiler proved for each use of a generic function.

```sh
build/blade_rel audit --status --std test/blade/stdlib/std_seq.blade
```

### Compute a constant during compilation

Use `comptime` in a typed constant to generate a table during compilation
instead of filling it at startup.

```lisp
(const Answer u64 (comptime (+ 20 22)))

(const Squares
  (array u8 8)
  (comptime
    (body
      (let (mut table) (type (array u8 8)))
      (for i 0 (len table)
        (set! (at table i) (u8 (* i i))))

      table)))

(enum Phase u8
  (Idle 0)
  (Ready 1))

(struct Slot
  (code u16)
  (state Phase))

(fn make-slot ((i u64)) Slot
  (let (mut r) (Slot 0 Phase.Idle))
  (when (> i 0)
    (set! r.code (u16 (* i 42)))
    (set! r.state Phase.Ready))
  r)

(const Slots
  (array Slot 2)
  (comptime
    (body
      (let (mut rows) (type (array Slot 2)))
      (for i 0 (len rows)
        (set! (at rows i) (make-slot i)))

      rows)))
```

`(at Squares 7)` yields 49 and `(at Slots 1 code)` yields 42. `audit` shows
exported constants. For records, payload enums and record arrays it prints
the little-endian bytes, including enum tags and zero-filled padding.

Use booleans, unsigned integers, records and enums. Fixed arrays can hold
unsigned integers, records or enums. You can use earlier folded constants.
Omit an initializer only when zero is valid for every field, including enum
tags. Helpers take and return values by copy. They can use local mutation,
`for`, `if`, `cond` and `match`. They cannot use references, slices, record
invariants, effects, attributes, proof clauses or recursion. The compiler
checks calls in skipped branches but evaluates only the selected branch.
It never runs host code or reads files on behalf of the expression.

Each module gets 1,048,576 steps, 256 active frames, 1 MiB of working
storage and 64 KiB of results. Zeroing storage and copying aggregate values
or results cost one step per byte. Traps, unsupported operations and
exceeded limits stop compilation, even for unused constants.

## What the checks establish

Compare the word counter's contracts with its resource limits. The first
command checks exported contracts. The second also checks bounds. The last
shows how each function contributes to the cost.

```sh
build/blade_rel audit --strict --std=LinuxHost examples/wc.blade
build/blade_rel audit --strict --nonfunc --std=LinuxHost examples/wc.blade
build/blade_rel cost --std=LinuxHost examples/wc.blade
```

### Contracts

A `spec` states what callers must supply (`requires`) and what the function
promises (`ensures`). For `App.app`, `ensures [proved] (<= result 1)` limits
the return value to zero or one. It says nothing about the printed counts.

`audit` lists public contracts and assumptions. `--status` shows proof results
but assumes well-typed bodies and allows missing imports. `--strict` requires
all imports, checks concrete function bodies and exits 6 for unproved
exported contracts or struct invariants. Private claims can remain unproved.
A proof hint alone does not prove a contract. The standard library marks
assumptions about Linux system calls with `trust`.

### Resources

`build --nonfunc` checks stack, heap and steps, rejecting unknown costs.
Heap counts bytes requested, not live storage. Steps count work, including
calls, not time. This build also checks struct invariants like the
[meter's limit](examples/meter/meter.blade) of 100 ticks.

Omit `bounds` to infer all three limits and check resources for the whole
build. Explicit limits are ceilings. Omitting heap from `bounds` allows no
allocation.

Add `--nonfunc` to `--status` or `--strict` to check bounds too. Supply a
complete native program. A failed resource check stops the audit before it
prints a report. `proved_bounds` counts checked limits. For generated effect
handlers the compiler infers heap and step costs instead of checking
inherited limits. These limits stay `[unproved]`. Without `--nonfunc`, all
bounds stay `[unproved]`.

`cost` runs the same checks as `build --nonfunc` without writing an executable.
Each line identifies a function and its machine-code frame. Follow `via` to
find the largest contributing calls. `repeat` includes enclosing loops.
`charged` uses a callee's declared limits when present. `inferred` uses its
body instead. The check uses `charged` to compute the remaining `spare`.

### Machine code

A normal native `build` checks control flow, calls and stack use. `verify`
repeats those checks without source. For `(ct)` functions, it looks for
branches and addresses that depend on secrets. It does not measure timing
or prove that the executable matches its source.

Use `--certificate=PATH` to build a single module in the supported subset.
This writes an executable and a separate translation certificate. `verify`
does not accept this output format. Certificates and the ARM64 and Wasm32
targets require explicit bounds. Use `trace` only for diagnostics.

```sh
build/blade_rel build --certificate=build/probe.btv test/blade/nonfunc/entry.blade -o build/probe
build/blade_rel trace --std=LinuxHost examples/wc.blade -o build/wc-trace
```

## Work with modules

Put the command before its options. A native program must export one `main`
taking no arguments and returning `u64`. Use `check` for syntax and purity.
Pure code can update buffers but cannot perform external I/O. `fmt` prints
canonical source. Never redirect it over the input.

```sh
build/blade_rel --help
build/blade_rel fmt examples/wc.blade
build/blade_rel check --std examples/wc.blade
```

`--std` resolves missing imports from the [catalog](src/std/catalog).
`--std-dir DIR` uses the catalog and relative paths under `DIR`.

A manifest selects files by build mode, target and flags. For example,
[these two rows](test/property/bytering_variants.blade) test different
implementations of one module. `check` and `audit` accept `--row` by name or
`--all-rows` in declaration order. With `--nonfunc`, select one x86-64 Linux
release row.

```sh
build/blade_rel audit --manifest test/property/bytering_variants.blade --row primary
build/blade_rel audit --manifest test/property/bytering_variants.blade --all-rows
```

### Query a program

`inspect` prints one parenthesized record per module without resolving
imports or proving contracts. To query a declaration, name it as
`Module.name` and supply its imports. Queries take files, not manifests.

```sh
build/blade_rel inspect examples/wc.blade
build/blade_rel inspect --describe App.app --std examples/wc.blade
build/blade_rel inspect --callers App.count --std examples/wc.blade
build/blade_rel inspect --effects App.app --std examples/wc.blade
build/blade_rel inspect --affected App.count --std=LinuxHost examples/wc.blade
build/blade_rel inspect --why-unproved App.app --std-dir src/std examples/wc.blade
build/blade_rel inspect --why-slow App.app --std=LinuxHost examples/wc.blade
```

- `--describe` shows a function's contract or a constant's evaluated value.
- `--callers` finds direct calls. Here it prints
  `(callers App.count App.count-input)`. Callers include constant initializers.
  Query a generic function to include calls to its specializations.
- `--effects` shows declared capabilities and inferred reads and writes for
  the function and the functions it can call.
- `--affected` follows calls and constant uses back through private helpers to
  exports. Here a change to `App.count` affects `App.app` and `LinuxHost.main`.
  For a type, query its module instead. This follows imports in reverse.
  Results include the target module and follow input order.
- `--why-unproved` reports `open-effect` here because `Console` has no handler.
  Supply `--std=LinuxHost` to include it. For a `disjoint` requirement,
  `needs-mut-ref` means a write through a shared reference does not prove
  exclusive access. Each gap lists the clause kind, reason and expression
  (showing only unproved conjuncts, such as `uninterpreted-predicate`).
- `--why-slow` needs a complete program. It checks the native image without
  writing it. It reports generated code, `frame-bytes`, verified stack peaks,
  `register-spills`, emitted `bounds-checks`, vector paths and static
  `loop-depth`, not timings. A guarded path depends on CPU features at run time.

### Reuse work across builds

Builds do not cache by default. With no import cycles, `--cache=DIR` writes
one `.biface` and `.bproof` pair per module to an existing directory.

For an editor or build worker, keep one compiler process open. Send one
`(build)` line per request. This example builds the meter twice.

```sh
printf '(build)\n(build)\n(quit)\n' | build/blade_rel session examples/meter/*.blade -o build/counter
```

The replies are `(ok rebuilt)` and `(ok unchanged)`. The compiler rechecks
edited modules. It can reuse an importer's code and replay its proofs when
an edit preserves the module's interface. The interface includes contracts
and simple return expressions that callers can inline. A matching hash is
not enough. The compiler also compares the relevant syntax and source text.

Even with unchanged inputs, the compiler checks the machine code and writes
the executable from memory. It never reads the old output or writes cache
files.

Keep file names, output and flags fixed. Use explicit files with optional
`--nonfunc` or `--invariants`, not `--std`, `--manifest` or `--cache=DIR`.
The step budget applies per request. There is no request limit. Send `(quit)`
or close standard input to stop. On error, the process exits nonzero.

## Test what the contract leaves open

### Change one expression

Mutation testing asks which changes the compiler, proofs or tests catch.
For example, replacing `(> b 13)` with `(>= b 13)` still counts `red green`
correctly but treats a carriage return as part of a word.
`printf 'red\rgreen\n' | build/wc` prints `1 2 10`. The changed version prints
`1 1 10`.

```sh
build/blade_rel mutate examples/wc.blade
build/blade_rel mutate --all examples/wc.blade
build/blade_rel mutate --index 11 examples/wc.blade
```

`mutate` lists possible changes in source order. Mutation numbers, file
numbers, lines and columns start at one. `--all` adds byte edits. Ranges
start at zero and exclude the end byte. `--index` prints only the changed
module. Keep file order fixed. Change 11 alters the carriage return test.

### Run a mutation campaign

The [standalone runner](test/mutation/project.blade) tests changes to a
single file. Only run it on trusted projects. It executes the original and
each successfully built mutant with your permissions. This example uses
the meter client as a test.

```sh
build/blade_rel build --std src/lex.blade src/parse.blade src/mutate.blade test/mutation/project.blade -o build/blade-mutate
build/blade-mutate build/blade_rel examples/meter/meter.blade examples/meter/main.blade
```

Pass the compiler path, the file to mutate, a test with a `main` function
and any additional source files. You can copy both binaries to another
project. Run them from a writable directory. The runner checks that the
original builds and passes, then stages each change in a private directory
without editing the source. It emits one verdict per site in the order
shown by `mutate --all`, then a summary.
The meter client catches all changes in this example. If you see
`(survived (mutation 2 ...))`, use `--index 2` on the same source file to
inspect the change that passed the test.

Tests should return zero for success and one for failure. An assertion
failure also kills a mutant. The runner exits 0 if none survived, 1 if
any survived and 2 on an error, including a failed baseline, unexpected
test exit or child timeout (10 seconds). It does not compare printed
output.

Use [test.sh](test.sh) with `--mutations` for the compiler and standard
library. A surviving change can reveal a missing test. For ByteRing and
BTree, `--witness` searches for a short sequence that distinguishes a change
from the original. Use `--replay` with the reported hex seed to repeat it.
Finding no such sequence does not prove equivalence.

### Shrink and replay a failure

The [bit set example](test/property/model.blade) checks each operation and
its effect on state against a model. On a mismatch,
[check-model](src/std/testing/property.blade) removes actions and simplifies
arguments. No single allowed deletion preserves the failure, but a shorter
trace may exist. E142 reports the reduced trace and a hex seed. Rerun the
program with that seed. Here seed 2 passes silently.

```sh
build/blade_rel build --nonfunc --std test/property/model.blade -o build/bits
build/bits --seed 2
```

The [ordered collection tests](test/property/ordered.blade) compare sort
and B-tree operations against simple models. Replay up to 64 bytes of input.
Each byte supplies one sort key and one B-tree action. The low five bits
give the key. A set high bit removes it. Otherwise the upper bits give the
value to insert. Use `--hex -` for an empty input.

```sh
build/blade_rel build --nonfunc --std test/property/ordered.blade -o build/ordered
build/ordered --hex 7f5b
```

Deterministic simulation testing (DST) uses a seed to reproduce event order,
timing and faults. In the [replicated log](test/blade/simulation/dst_test.blade),
seed 32 exposes an injected bug. A restart loses acknowledged data. The
`--dst` tests reduce the failure from 38 turns to 8 and replay it.

## Measure proof coverage and size

Bootstrap the current sources before measuring them. The first command
prints the report. The second checks it and prints only test counts.

```sh
./bench/check_report.sh build
./bench/check_report.sh --check build
```

The [report driver](bench/report_driver.blade) checks that both compilers
reproduce themselves byte for byte. With `--check` it also compares Dev and
Release builds of the [reporter](bench/report.blade), independently recounts
the rows and tests invalid inputs. Expect `report_rows=15 report_controls=16`.

### Read the audit rows

`audit=compiler` counts the compiler alone. `audit=src` includes that same
compiler plus the standard library except [entry modules](src/std/entry/).
Do not add the two rows together. Each ratio is proved clauses over total
clauses, not a count of functions.

- `export_clauses` combines `export_ensures`, `export_requires` and `export_inv`
  (struct invariants). Clauses under `open` count as unproved.
- `clauses` adds `private` and `loops`. Each loop invariant counts once in
  `loops`, even in a private function.

These counts come from `audit --status`, not `--strict`. They exclude
uninstantiated templates and resource bounds. The separate `unproved_bounds`
count reflects that this audit did not check resources. Use `--nonfunc` on
a complete program to check its bounds.

### Read the size rows

The first row lists executable sizes in bytes. `seed_bytes` counts only
`hex0` and `asm0`. Compare `blade1_bytes` (Dev) and `blade_rel_bytes` (Release)
with the corresponding `profile` rows. Each `total_bytes` includes 120 bytes
of ELF headers, `code_bytes` and `trailer_bytes`. The five `tier` rows below
each profile rank functions by size, including inline data. `max_declared_stack`
is the largest declaration, not a measured stack peak.

## Measure performance

Run `bench/scoreboard.sh --paired --samples 3` for a cold bootstrap, compiler
timings and [native workloads](bench/blade/checksums.txt). This command
needs GCC, `taskset` and 800 MB of memory.

- `bootstrap` times one build from the seeds. The self-compilation and
  verification rows show medians of three runs. The word counter row
  averages 16 checked builds per sample, including process startup.
- For each workload the runner rotates raw Release (no final audit),
  checked Blade (`blade build`) and GCC (`-O3`) on one CPU. Compare `native`
  with `native_build` to distinguish raw from checked output. A refused
  build gets no timing.

To compare just checked Blade and GCC with the compiler you built, run
`bench/run_native.sh --checked --compare-c --trials 3`. Both commands check
workload checksums. Each trial times five samples after a warmup. The
reported time is the median of the trial medians. Speedup is GCC time
divided by Blade time, so a value above one favors Blade. Use `--cpu ID` to
select the same CPU across runs.

Run `test/blade/dst.sh` to check the replicated log and measure simulation
steps per second. It reports the median of seven runs after a warmup.

## Repository guide

- [grammar/](grammar/blade.ebnf) defines the syntax. [src/](src/) contains
  the compiler and [standard library](src/std/).
- The [test runner](test/runner/) checks [sample programs](test/blade/),
  [proof replay](test/proof/) and [diagnostics](test/runner/diagnostics.cases).

[bootstrap.sh](bootstrap.sh) builds the compiler from [seed/](seed/),
[lisp/](lisp/) and [boot/](boot/). The first pass ignores proofs and purity.
Dev and Release must each reproduce themselves byte for byte. This checks
reproducibility, not correctness.

Seed bytes: hex0 257 + asm0 1,268 = 1,525. Lisp0: 6,843 bytes.

[check.sh](check.sh) checks formatting, imports, seed sizes and agreement
between Dev and Release audits. Run [test.sh](test.sh) with `--full` for
the full suite. It rebuilds from the seeds and needs standard shell utilities
and `/proc`. Expect diagnostics from deliberate failures and a final `PASS`.
