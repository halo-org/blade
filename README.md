# Blade

Blade is a small, statically typed language for systems programming on
x86-64 Linux. You control where data lives, how much memory a function
can use and which parts of a program can talk to the outside world.
Blade compiles to standalone executables without a garbage collector.

A [meter](examples/meter/meter.blade) stops at 100. Its contract says what
happens on the last tick, how much stack a tick can use and which state it
can change. Blade checks those promises before publishing an executable.
The [status board](examples/status_app) uses the same ideas to limit the
size of a message and handle failures in a deterministic replay.

The compiler is written in Blade. You can build it from a small machine-code
seed without installing a compiler, linker, package manager or proof solver.

## Quick start

Use a trusted checkout on x86-64 Linux, on a filesystem that allows execution.
From the repository root, run:

```sh
./bootstrap.sh build
export PATH="$PWD/build:$PATH"
```

The [bootstrap script](bootstrap.sh) produces **build/blade**. It needs only
`/bin/sh`, `mkdir` and `chmod`. The script checks that both the development
and release compilers reproduce themselves byte for byte.

The [meter client](examples/meter/main.blade) ticks 100 times, tries once
more and checks that the count stays at 100.

```sh
blade build examples/meter/meter.blade examples/meter/main.blade -o build/meter
build/meter
blade verify build/meter
```

All three commands are silent on success. `build` checks the source and
verifies the machine code before publishing the executable. Running the
program checks its assertions. `verify` repeats the machine-code checks
without needing the source. It doesn't check that the meter stopped at 100.

To build, verify and run in one step, use `test`. To time repeated runs,
use `bench`:

```sh
blade test examples/meter/meter.blade examples/meter/main.blade
blade bench --trials 3 examples/meter/meter.blade examples/meter/main.blade
```

The benchmark prints the code size and the median and minimum elapsed
times in milliseconds. For a program this small, much of the time goes
into starting the process.

Next, [print a greeting and build your first project](doc/first-project.md).
Prove a length bound for a pure scanner, test it and run the executable.
Then compare two memory budgets for a handler that saves the line. When
a program has [inline tests](doc/ergonomics.md), `blade test` runs them
**instead of** `main`.

Some larger examples use library operations or handlers that the prover
cannot yet translate. If a command reports `E006`, verification stopped.
No new executable was published and no tests ran. Resolve that diagnostic
before running the output. See [checking proofs](doc/proofs.md) for how
to distinguish an unsupported operation from an unproved condition.

## Contracts and proofs

Put parameter types, permissions and conditions in a `contract` and the
implementation in a separate `fn`. The [contract guide](doc/contracts.md)
shows how to guarantee a function never grants more than eight slots,
regardless of how many a caller requests.

Use `blade check` to verify the guarantee without writing an executable.
The [proof guide](doc/proofs.md) starts with a slice read and builds up
to induction on a tree. The same proofs are mandatory for `build`, `test`
and `bench`. Extra laws are optional to write. Once stated, even a private
lemma that nobody calls has to hold. Inspect trust dependencies with
`blade inspect --assumptions`.

Every top-level `fn` needs a matching contract. A local `fn` or a handler
method supplies its own binders.

## Language tour

### Read a function

The [status board](examples/status_app/status.blade) has room for 32
bytes of text. Before reading `save-card`, predict what happens if a
client sends an empty message, exactly 32 bytes or 33 bytes.

Blade puts the operation first. `(len message)` gives the number of bytes
and `(> n 32)` tests whether `n` exceeds 32. These parenthesized forms are
called S-expressions. A top-level `contract` gives the parameter types
and result type. Its `fn` supplies the body, repeating the parameter names
without their types. Here `message` is a slice of bytes (`u8`), `now` is
an unsigned 64-bit timestamp (`u64`) and the result is a boolean (`bool`).

```lisp
(contract save-card (params (book (mut-ref Board)) (message (slice u8)) (now u64))
  (returns bool)
  (uses (write book) (read message))
  (bounds (stack 56) (heap 0) (steps 520))
  (ensures
    (implies result (!= (len message) 0))
    (implies result (<= (len message) 32))))

(fn save-card (book message now)
  (let n (len message))
  (when (== n 0) (return false))
  (when (or (> n 32) (> n (len book.text))) (return false))
  (for i 0 n
    (invariant (<= i n) (<= n (len book.text)))
    (set! (at book.text i) (at message i)))

  (assert (<= n 32))
  (set! book.size n)
  (set! book.saved now)
  true)
```

- `let` names the length `n`. If either `when` condition holds, `return`
  exits early. An empty message and a 33-byte message both leave the old
  status intact and return `false`.
- `for` includes its lower bound and excludes its upper bound. For 32
  bytes it visits indices 0 through 31. `at` selects an element and
  `set!` copies a byte into the board. The invariant keeps `i` at most
  `n` and `n` within the capacity of `book.text`.
- After the copy, `save-card` records the length and timestamp. Its last
  expression, `true`, gives the result. Both `ensures` clauses say what
  follows from success: the message contains at least one byte and at
  most 32. Neither promises that the bytes were copied correctly.

Each file defines one module. `Status` exports `session`, not `save-card`.
Other modules can run a session but can't bypass it to update the board.

### Choose storage and borrow it

A local binding is immutable by default. Here `mut` lets us change an index
and an array. Each `Row` has a `count` field of type `u64`. The array starts
with eight zeroed rows. The first write changes just one field.

```lisp
(let (mut rows) (type (array Row 8)))
(let (mut i) 0)
(set! (at rows i count) 42)
(let first (type u64 (at rows i count)))
(set! i (+ i 1))
```

To let a function use storage without copying it, pass a **loan**. Use
`ref` for a shared read and `mut-ref` for an exclusive update. A `slice`
borrows a range of elements for reading. Use `mut-slice` to write them.
That's why `save-card` takes a `mut-ref` to the board but only a `slice`
of message bytes. The caller owns both buffers.

The [meter module](examples/meter/meter.blade) exports the type `Meter` but
keeps its fields private. It declares `(inv (<= self.ticks 100))`. This
**struct invariant** says a valid meter never holds more than 100 ticks.
Clients create an empty meter, read it with `value` and update it with `tick`.
They cannot assign to `ticks` directly. A struct can opt into public fields
with `(open-record)`.

```lisp
(let (mut meter) (type Meter (empty-meter)))
(for i 0 100
  (invariant (<= i 100) (<= i (value (ref meter))) (<= (value (ref meter)) i))
  (assert (== (value (ref meter)) i))
  (assert (tick (mut-ref meter))))
```

The read ends before `tick` takes the exclusive loan. After the loop, the
next `tick` returns false and leaves the count at 100. The compiler tracks
loans through their last use. Shared reads can overlap. For an exclusive
loan, use separate storage, distinct fields or ranges the compiler can show
do not overlap. Use `window` to select a range of an array or slice. A
window of a shared loan stays read-only. These checks need no runtime locks.

Some data must stay with a single owner. Mark a type `no-copy` to make
passing a value transfer ownership. Use `linear` when each owner must also
account for the value on every exit, and `local` when it must not cross a
thread boundary.

### Set a resource budget

The declaration on `tick` says `(bounds (stack 24) (steps 15))`. It allows
24 bytes of stack and 15 steps. Leaving heap out of an explicit budget
allows no allocation. An exported function can omit `bounds` for a derived
stack and step budget with zero heap bytes. A private function without
`bounds` can also infer its heap use.

- **Stack** covers the peak along a chain of calls, not just local variables.
- **Heap** counts bytes requested, not the maximum number still in use.
- **Steps** bound work, including calls and loop iterations. They aren't
  clock cycles or a promise about elapsed time.

`build` checks struct invariants and all three budgets. It rejects
unknown or excessive costs. To find where the budget goes, run:

```sh
blade inspect --cost examples/meter/meter.blade examples/meter/main.blade
```

Find `Meters.tick`. Compare its stack `bound` of 24 bytes with its
`peak`. It charges zero heap bytes and 15 steps. Now look at `Count.main`.
The `via` in its step report points to `Meters.tick` with `(repeat 100)`
for the loop. `charged` uses a callee's stated limits when available.
`inferred` uses its body.

When work grows with an input, state a limit such as
`(bounds (steps (+ 64 (* 16 (len xs)))))`. This allows 64 steps plus 16
per element and derives the stack limit. See [types and resource
bounds](doc/types-and-resources.md) for a complete scan and examples of
checked construction and ownership.

### Use two-phase allocation

If the size depends on input, the host can choose a capacity, check the
layout and map the storage once with
[Workspaces](std/system/workspace.blade). Pass disjoint slices of that
storage to a `(pure)` module. Its functions can use a
[Scratch](std/core/scratch.blade) cursor for temporary space without
requesting another byte from the operating system.

To grow a table between batches, supply the replacement buffers yourself.
The collection checks capacity before writing to the new storage. See
[the workspace example](examples/hardmode_workspace) for this approach
to keeping the kernel at `(heap 0)`. Use `blade inspect --cost` to check for large
stack frames and copies too.

### Choose and unpack values

`if` selects one of two values. `cond` tries conditions in order and falls
back to a default. `match` selects by the variant of an enum. Only the
selected branch runs.

```lisp
(let sign (if negative 1 0))
(let width (cond (on (< n 128) 1) (on (< n 16384) 2) 3))
(let value (match option (case (or Empty Pending) 0) (case (Full x) x)))
(set! (at buffer i) value)
(advance cursor)
```

Here `Empty` and `Pending` carry no data. `Full` carries a value that the
last case names `x`. A match must cover every variant exactly once. A call
like `(advance cursor)` can stand alone if it returns `unit`, the type for
no useful result.

A pattern can name several fields at once. This example defines a pair
and an enum that can hold a pair or indicate that it's missing.

```lisp
(struct Pair
  (x u64)
  (y u64))

(enum MaybePair u8
  (Missing 0)
  (Present 1 Pair))

(contract sum (params (p Pair)) (returns u64))

(fn sum ((a b)) (+ a b))

(contract total (params (option MaybePair)) (returns u64))

(fn total (option)
  (let (x y) (Pair 20 22))
  (match option
    (case (Present (a b)) (+ a b))
    (case _ (+ x y))))
```

`sum` binds both fields in declaration order. `total` uses the same pattern
inside a variant. The final `_` matches any remaining case. Here it selects
the default pair, whose sum is 42.

### Reuse an operation across types

A local function can name a repeated comparison. The status application
uses this one to reject timestamps that move backwards:

```lisp
(fn regressed ((earlier u64) (later u64)) (> earlier later))
(when
  (or (regressed first second) (or (regressed second third) (> third 0xffffffff)))
  (return 0))
```

A **generic** function can work on different element types. For example,
[Seq](std/collections/seq.blade) can search an array of rows if you tell it
how to recognize a match. It can sort the same array if you tell it which
row belongs after another.

```lisp
(let target (u64 42))
(let found (find-index rows (fn (r) (== r.count target))))
(sort-by rows (fn (a b) (> a.count b.count)))
```

Blade infers that `r`, `a` and `b` are rows. The first function also reads
`target`. The search returns index zero before the sort. The sort puts the
row with count 42 last. These function arguments must be pure. Blade
specializes the operation at compile time rather than looking up a function
on every iteration.

The same operations work on bytes. `count-if` counts the bytes above 98.
`filter-map-fold` selects them, adds one to each and sums the results
without building a temporary array.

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

The matches are `c` and `d`. The total is 100 + 101. To see proof results
for concrete uses of generic functions, inspect the [sequence tests](test/blade/stdlib/std_seq.blade):

```sh
blade inspect --status --std test/blade/stdlib/std_seq.blade
```

### Build a lookup table at compile time

Use `comptime` to compute a constant instead of running initialization code
at startup. The first table below holds squares. The second holds records
with a numeric code and a state.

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

(contract make-slot (params (i u64)) (returns Slot))

(fn make-slot (i)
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

`(at Squares 7)` yields 49 and `(at Slots 1 code)` yields 42. Evaluation is
bounded and cannot read files or call the host. A trap or an exceeded limit
stops compilation.

## Algebraic effects

### Run one application with two consoles

The [status board](examples/status_app) accepts up to three HTTP requests in
one batch. A client can post a message to `/status`, fetch it as JSON or
read an HTML page at `/`. How would you test a write that fails halfway
through a reply? Or a message that becomes stale between two reads?

Blade separates a request for an operation from the code that performs it.
An **effect** names a set of operations. A **handler** supplies their
implementations. For example, the [driver](examples/status_app/driver.blade)
declares `(uses Console)`. It can ask to read or write bytes without knowing
whether the other end is a Linux pipe or an array.

- The [Linux handler](std/entry/host_linux.blade) calls the operating system.
  The [application](examples/status_app/app.blade) runs the driver with
  timestamps 0, 1 and 2. This is a synchronous handler. A write returns its
  result directly to the caller.
- The [replay program](examples/status_app/replay.blade) calls the same
  driver with an in-memory console. It controls how many bytes each read
  and write can transfer, when they fail and which timestamps to supply.
- In both cases the [session](examples/status_app/status.blade) is pure.
  It reads request bytes and writes into a caller-owned response buffer.
  Its handlers answer `Clock` requests from the supplied timestamps and
  `Store` requests from a local record. It never opens a socket.

The replay needs no server, network or real clock. The test command
checks the driver, effect handlers and imported modules before running
any scenario:

```sh
blade test --std examples/status_app/page.blade examples/status_app/status.blade examples/status_app/driver.blade examples/status_app/replay.blade
```

The replay checks 16 scenarios, eight timelines and eight transfer sizes,
for 1,024 combinations. It compares the result, bytes consumed and exact
output against expectations. It also cuts off replies at each byte boundary.
This is **deterministic simulation testing** (DST). The test controls the
events instead of hoping the operating system produces the right failure.

### Suspend a request and answer it later

The function `fetch` declares `(uses Bus)`. It calls `Bus.ask` and uses
the reply on the next line, whether the reply arrives now or later.
That's what **uncolored** means: you don't write a separate asynchronous
version of `fetch` or its callers.

The example checks each reply and frame at runtime. `main` returns 1
on a mismatch and 0 when every check passes. `sync` answers immediately. In `step`, the handler uses `escape`
to return the request to a scheduler. The scheduler calls `step` again
with the reply. In either case `fetch` combines the reply with the
original seed using bitwise exclusive-or (`^`).

```blade
(module Job
  (export main)
  (import)

  (effect Bus
    (contract ask (params (x u64)) (returns u64)))

  (contract fetch (params (seed u64)) (returns u64) (uses Bus))

  (fn fetch (seed) (let response (Bus.ask (+ seed 7))) (^ response seed))

  (contract sync (params (seed u64)) (returns u64))

  (fn sync (seed) (handle (fetch seed)
      (with Bus
        (op ask ((x u64)) u64
          (+ (* x 3) 7)))))

  (struct Frame
    (pc u64)
    (live u64))

  (contract step (params (f (mut-ref Frame)) (reply u64)) (returns u64)
    (uses (write f)))

  (fn step (f reply)
    (resume f reply
      (handle (fetch reply)
        (with Bus
          (op ask ((x u64)) u64
            (escape x))))))

  (contract main (params) (returns u64) (uses))

  (fn main ()
    (let (mut frame) (type Frame))
    (let request (step (mut-ref frame) 6))
    (when (!= request 13) (return 1))
    (when (!= frame.pc 1) (return 1))
    (when (!= frame.live 6) (return 1))
    (let value (step (mut-ref frame) 46))
    (when (!= value 40) (return 1))
    (when (!= value (sync 6)) (return 1))
    (when (!= frame.pc 16) (return 1))
    0))
```

Follow the two calls to `step`:

1. The caller supplies a zeroed frame and the seed 6. The request is 6 + 7,
   so `step` returns 13. The frame records the suspension point in `pc`
   and saves the seed in `live`.
2. The caller supplies 46, the answer `sync` would give for 13. Execution
   continues just after `Bus.ask`. Both versions return 40. The frame now
   has `pc` equal to 16, which means complete.

Each suspension is **one-shot**. A reply consumes it. Resuming a
completed frame traps. Give each task its own frame so a scheduler
can choose which task gets the next reply.

Blade compiles `sync` to direct calls. In `step`, the form
`(resume f reply (handle ...))` tells Blade to flatten nested calls into
one state machine. Dispatching on `pc` takes O(1) time. **Zero-cost**
here means the task needs only its caller-owned frame between calls,
not a suspended stack, heap allocation or background scheduler. Saving
values and processing a reply still take time.

Suspension does not exit a scope. When an escape exits scopes, each runs
its reached `defer` cleanups in reverse order, including in skipped calls.
See [cleanup across calls](doc/types-and-resources.md). The comparisons
above test one schedule. No contract here claims that `sync` and `step`
agree for every schedule.

Use straight-line scalar operations, named calls and counted loops, with
at most 15 suspension sites per task. Keep only scalar values across a
suspension, not borrowed buffers. Give `live` enough slots for the busiest
site. Use a fixed array for several values.

### Replay a schedule and measure the work

A [larger bus example](test/blade/effects/suspend.fixture) checks 32
interleaved tasks against synchronous calls. Compare its costs with the
[benchmark tasks](bench/async/effects.blade), then run those tasks with a
[deterministic scheduler](bench/async/dst.blade):

```sh
blade inspect --cost test/blade/effects/suspend.fixture
blade inspect --cost --std bench/async/effects.blade bench/async/dst.blade
blade test --std bench/async/effects.blade bench/async/dst.blade
```

Compare the heap entries for `Suspend.step` and `AsyncTasks.resume-echo`.
Both charge zero bytes. The former has a written `(bound 0)`. The latter
has `(bound inferred)`.

The test interleaves 16 tasks under 259 schedules, including partial
transfers and retries. It also deliberately shares a frame between
tasks. The output `events=320->2 replay=5,9` shows how a failing schedule
shrinks to two events: task 9 resumes task 5's request instead of
starting its own.

For an optional comparison with [C](bench/async/reference.c) compiled
with GCC `-O3`, run [./bench/async/run.sh](bench/async/run.sh) with
`--check` to verify the checksums or `--trials 7` to time seven runs.
Timings require GNU `readelf` as well as GCC and include setup and
checksum work.

- The `effects`, [`manual`](bench/async/manual.blade) and `gcc` rows
  report median nanoseconds per resume in a 128-task in-memory scheduler
  and per 16-byte socket round trip using `epoll`.
- Compare `uring-effects` with `uring-manual` when both are available.
  These Blade variants batch 32 echoes with `io_uring`. Comparing either
  with `gcc` changes the I/O method too. If ring setup is unavailable,
  the script still checks an [in-memory model](bench/async/ring.blade).

## Verification and testing

### Ask what was proved

A contract states what a caller must supply (`requires`) and what the
function promises in return (`ensures`). `inspect --status` runs the contract
prover and reports evidence for each clause. An unproved clause is not a
counterexample. For example, a precondition can lack caller evidence even
when the function meets its contract. Use `check` for verification and
`inspect --cost` for resource charges.

```sh
blade inspect --status examples/meter/meter.blade examples/meter/main.blade
blade inspect --status --std=LinuxHost examples/status_app/page.blade examples/status_app/status.blade examples/status_app/driver.blade examples/status_app/app.blade
```

- A new meter starts at zero, `(== result (Meter 0))`. Reading the meter
  leaves it alone, `(unchanged meter)`. Both postconditions of `Meters.tick`
  are `[proved]`. The status report does not verify the stack or step bounds.
- Under `Status.save-card`, compare the two postconditions with the loop
  invariant `(<= i n)`. Under `Page.status-page`, compare the
  requirement that the buffers be disjoint with the guarantee that the
  result fits in `out`. Evidence for one does not establish the other.

### Require an explicit guarantee

An export can omit `ensures`. To require a postcondition on every
exported function, use `--require-export-evidence`. This command
**should exit with status 6**:

```sh
blade check --require-export-evidence test/blade/nonfunc/entry.blade
```

[Probe.main](test/blade/nonfunc/entry.blade) has resource bounds but no
postcondition. Look for `E006` at its contract. This option does not
judge whether a postcondition is strong enough for your application.

A proof covers the stated clause under its assumptions, including any
explicit `trust` declarations. A test covers only the inputs it ran.

### Run a specification and shrink a failure

An executable specification can be a simpler implementation of the intended
behavior. The [bit set test](test/property/model.blade) generates operations
and checks both the return values and the resulting bits against a model.
Run just seed 2, either through the compiler or with a saved executable:

```sh
blade test --std test/property/model.blade --replay 2
blade build --std test/property/model.blade -o build/bits
build/bits --seed 2
```

A passing test is silent. If verification fails, the test never starts.
Do not run an old executable after a failed build. On a test mismatch,
[check-model](std/testing/property.blade)
removes actions and simplifies arguments while preserving the failure. This
is **shrinking**. The reduced example need not be the shortest possible one.
The diagnostic reports the expected and actual results and a seed to replay.

Some tests also accept the exact input. For example, the
[ordered collection tests](test/property/ordered.blade) use each byte as a
sort key and a B-tree operation. Replay these two bytes:

```sh
blade build --std test/property/ordered.blade -o build/ordered
build/ordered --hex 7f5b
```

### Check that a test can fail

A **mutant** is a program with one intentional change. `blade test --mutant N`
tests change number `N` without editing the source. To see a real failure,
start with the original [UTF-8 decoder](std/encoding/utf8.blade). Then change
a boundary comparison so the decoder accepts the first surrogate code point,
which is invalid in UTF-8.

```sh
blade test --std std/encoding/utf8.blade test/property/negative.blade --replay 7
```

Continue only after the original passes. A failure to verify the original
does not distinguish the mutant. The next two commands **should fail with
exit status 1**. The first searches for a counterexample. The second
replays the reported seed.

```sh
blade test --mutant 33 --std std/encoding/utf8.blade test/property/negative.blade
blade test --mutant 33 --std std/encoding/utf8.blade test/property/negative.blade --replay 7
```

Look for `test_killed 33` and `E142`. The [property test](test/property/negative.blade)
reduces the failure to three bytes, `237 160 128`. The model rejects them
with width zero. The changed decoder consumes all three. A surviving mutant
might expose a gap in the test or be equivalent on valid inputs.

Keep important mistakes as permanent negative implementations. For example,
the [negative cases](test/mutation/negative_models.cases) include this exact
boundary error and a sort that misses the final element. They check that a
test or proof still rejects each broken implementation.

Try the same idea on the meter. List the sites in source order. `--all`
adds byte ranges and replacements. `--index` prints the changed module.
Keep the files in the same order when testing.

```sh
blade mutate examples/meter/meter.blade
blade mutate --all examples/meter/meter.blade
blade mutate --index 3 examples/meter/meter.blade
```

Site 3 changes `(>= meter.ticks 100)` to `(> meter.ticks 100)`. At 100
the guard now lets the count reach 101. Ask for an executable of the
changed program:

```sh
blade test --mutant 3 examples/meter/meter.blade examples/meter/main.blade -o build/broken-meter
```

Expect **exit status 6** and `E006`. Verification fails before the client
runs or an executable replaces the output file.

To test every site in one file, build the [campaign runner](test/mutation/project.blade).
Pass the path of the compiler, the file to change and the test program.
Only use trusted projects. Each runnable mutant executes with your permissions.

```sh
blade build --std compiler/syntax/lex.blade compiler/syntax/parse.blade compiler/diagnostics/mutate.blade test/mutation/project.blade -o build/blade-mutate
blade-mutate build/blade examples/meter/meter.blade examples/meter/main.blade
```

The runner first checks the original, then builds each change. Look
for `proof-killed` on mutation 3. Changes that pass verification also
run the tests. A test failure appears as `test-killed`.
Tests should return zero for success and one for failure. The runner
doesn't compare printed output.

## Command-line reference

### Know what a check establishes

A successful `check` covers the supplied modules, including imports. A
`build`, `test` or `bench` must pass those checks too. A separate law is
optional. If you write one, the verifier checks it even when it is private
and unused. See [sharing a law](doc/proofs.md)
for a two-module example.

The verifier cannot yet translate every language operation into a proof.
`E006` can mean an unsupported operation, a failed proof or an exhausted
solver budget. Start with the [proof diagnostic](doc/proofs.md) and the
line it marks. A failure in an imported module also blocks your program.
An `inspect` view can help locate the relevant contract or budget. It
does not waive a failed check.

### Declare the inputs

Blade takes explicit files. It doesn't search for a project in the current
directory, discover tests by filename or fetch dependencies. This fits a
build rule in Bazel. Declare the compiler, sources, any standard library
files and the output. Keep inputs and outputs separate.

- Pass one file per module, including imports. Put flags before the files
  and `-o OUTPUT` last for `build`. If a filename starts with a dash,
  include its directory so Blade does not read it as an option. A native
  program must export one `main` with no parameters and a `u64` result.
- `--std` fills missing imports from the [standard library catalog](std/catalog)
  under `std` relative to where you run the command. Use `--std-dir DIR` to
  set the root explicitly. Catalog paths are relative to that root.
- `--std=LinuxHost` adds a `main` for applications that export `app`.
  `--std=Replay` supplies a replay handler, not a `main`.
- There is no disk cache by default. `--cache=DIR` uses an existing
  directory for module interfaces and proofs. It requires acyclic imports.

### Choose a command

| Command | Use it to |
| --- | --- |
| `blade check` | Verify source without writing an image. |
| `blade build` | Run the same checks and publish the result to the path after `-o`. |
| `blade verify` | Repeat the native or GPU image checks without source. |
| `blade inspect` | Read declarations, dependencies, assumptions and resource costs without requiring a complete proof. |
| `blade test` | Build, verify and run inline tests or, if none, `main`. Return the exit status. |
| `blade bench` | Build and verify once, then time repeated runs with program output suppressed. |
| `blade fmt` | Print canonical source to standard output. Don't redirect over the input. |
| `blade mutate` | List changes to try with `test --mutant`. |

`check` and `build` check types, loans, effects, constant-time rules,
struct invariants and resource bounds. They also verify contracts and all
ghost laws in the input, including private laws. An unproved obligation
returns exit status 6. For a complete native program, `check` builds the
release image in memory and audits it just as `build` does. A library
without `main` has no executable to audit.

Use `--tests` to include inline tests and `--require-export-evidence` to
require postconditions on exported functions. `--jobs=N` selects 1 to 8
workers for certificate replay. It does not increase the solver budget.
`--format=sexp` prints a summary of checked goals and cache hits after
verification succeeds. A `no-clauses` count identifies functions with no
functional obligations. That is not evidence for an unstated property.

```sh
blade --help
blade fmt examples/meter/meter.blade
blade check --jobs=2 --format=sexp examples/exprc/machine.blade
blade check examples/meter/meter.blade examples/meter/main.blade
```

A failed verification leaves the existing executable, object file, header and
certificate unchanged. After verification, `build` stages each output
beside its destination, then renames it into place. Use a writable parent
directory and distinct regular files, not symbolic links. Each rename is
atomic. A pair of files isn't a single filesystem transaction.

For `test` and `bench`, put program arguments after `--`. Use `-o` to keep
the executable. Otherwise Blade removes its temporary files. `test` sets
`--tests` automatically and accepts `--replay` followed by 1 to 16 hex
digits. `bench` runs five trials by default and accepts `--trials` from
1 through 1,000.

### Ask about a declaration

`inspect` alone or with `--syntax` parses modules without resolving imports.
Use `--contracts` for linked signatures, `--proofs` for dependencies,
`--assumptions` for the trust report, `--status` for clause evidence and
`--cost` for resource charges. The proof views report gaps without requiring
a successful proof. They do not replace `check`. See [checking proofs](doc/proofs.md)
for how to read the results. To request S-expressions explicitly, put
`--format=sexp` after the selector.

For a declaration query, supply the module and declaration name and the
files needed to resolve imports.

```sh
blade inspect --syntax examples/meter/meter.blade
blade inspect --contracts examples/meter/meter.blade
blade inspect --proofs --format=sexp examples/meter/meter.blade
blade inspect --describe Meters.tick examples/meter/meter.blade
blade inspect --callers Meters.tick examples/meter/meter.blade examples/meter/main.blade
blade inspect --affected Meters.tick examples/meter/meter.blade examples/meter/main.blade
blade inspect --why-slow Count.main examples/meter/meter.blade examples/meter/main.blade
```

- `--describe` shows a declaration and its contract or a constant's value.
- `--callers` lists direct callers. Here `Count.main` calls `Meters.tick`.
- `--affected` follows uses back to exports. Changing `tick` affects both
  `Meters.tick` and `Count.main`. Query a module to follow imports instead.
- `--why-slow` reports static costs, not elapsed time. Look for the code
  size in bytes, the stack peak and the 100 loop iterations. This build
  of `Count.main` has no register spills or bounds checks.

To see how far an effect reaches, ask about the status board:

```sh
blade inspect --effects StatusDriver.drive --std examples/status_app/page.blade examples/status_app/status.blade examples/status_app/driver.blade
blade inspect --why-unproved App.app --std-dir std examples/status_app/page.blade examples/status_app/status.blade examples/status_app/driver.blade examples/status_app/app.blade
```

- `--effects` shows that the driver uses `Console` and reaches `Clock`
  and `Store` through `Status.batch`.
- `--why-unproved` explains gaps in the evidence. Here `open-effect`
  means the console has no handler. The command loads the standard
  library but doesn't select `LinuxHost`.

### Check several configurations or repeat a build

A [manifest](test/property/bytering_variants.blade) can name several sets of
inputs. Here the `primary` and `cursors` rows select different implementations
of the same byte ring. Inspect the selected providers before verifying a
row. Use `check --manifest FILE --row NAME` for one row. Replace
`--row NAME` with `--all-rows` to verify every row and compare the exported
statements, including linked proof dependencies, before ghost erasure.
A build selects one native release row.

```sh
blade inspect --assumptions --manifest test/property/bytering_variants.blade --row primary
blade inspect --assumptions --manifest test/property/bytering_variants.blade --all-rows
```

For an editor or build worker, keep a compiler process open. Give `session`
explicit files and a fixed output path. Send one request per line:

```sh
printf '(build)\n(build)\n(quit)\n' | blade session examples/meter/meter.blade examples/meter/main.blade -o build/meter
```

Expect `(ok rebuilt)` followed by `(ok unchanged)`. Blade can reuse work
between requests. A changed revision must pass the verification gates
before replacing the old image. Even when nothing changes, it checks the
machine code and writes the executable again.

### Check a GPU kernel without a device

The [streaming triad](examples/gpu/triad_map.blade) uses four-wide loads.
`check` verifies both target images in memory. `inspect --gpu` shows the
launch, buffer bindings and access pattern. Use `build` to write one
image and `verify` to check that image independently of the source.

```sh
blade check examples/gpu/triad_map.blade
blade inspect --gpu examples/gpu/triad_map.blade
blade build --target=spirv examples/gpu/triad_map.blade -o build/triad.spv
blade build --target=ptx examples/gpu/triad_map.blade -o build/triad.ptx
blade verify build/triad.spv
blade verify build/triad.ptx
```

Look for `(load-widths 4)` and `(verified spirv ptx)`. These commands do
not run the kernel. The host must enforce the checked launch and buffer
requirements. See the [GPU guide](doc/gpu.md) for the supported kernel
subset and the guarantees of the image verifier.

## Five examples to explore

### 1. Meter: test the last tick

Can a boundary error reach the [client](examples/meter/main.blade)?
Run site 3 without keeping an executable:

```sh
blade test --mutant 3 examples/meter/meter.blade examples/meter/main.blade
```

Expect `E006` and **exit status 6**. The invariant still applies. The
client never gets to call the faulty `tick`.

### 2. Status board: save and retrieve a message

Build the Linux version of the [status board](examples/status_app) from
the same page, session and driver as the replay. The last input is now
`app.blade`. The resulting program reads HTTP requests from standard input
through end of file and writes replies to standard output. It doesn't
listen on a port.

```sh
blade build --std=LinuxHost examples/status_app/page.blade examples/status_app/status.blade examples/status_app/driver.blade examples/status_app/app.blade -o build/status
blade verify build/status
```

Ask for the status before anyone posts a message. Expect `404 Not Found`.

```sh
printf 'GET /status HTTP/1.1\r\nHost: demo\r\n\r\n' | build/status
```

Now post `ok` and fetch it in the **same batch**. The board lives only
for one run. Both responses should say `200 OK` and contain the JSON
`{"message":"ok","stale":false}`.

```sh
printf 'POST /status HTTP/1.1\r\nHost: demo\r\nContent-Type: application/json\r\nContent-Length: 16\r\n\r\n{"message":"ok"}GET /status HTTP/1.1\r\nHost: demo\r\n\r\n' | build/status
```

### 3. Suspending tasks: compare two implementations

Run the same 259 schedules with [handwritten tasks](bench/async/manual.blade)
in place of [suspending effects](bench/async/effects.blade). Compare the
checksum and the two-event replay with the earlier run.

```sh
blade test --std bench/async/manual.blade bench/async/dst.blade
```

### 4. FizzBuzz: print a sequence

[FizzBuzz](examples/fizzbuzz.blade) asks for a console. `--std=LinuxHost`
connects it to standard input and output. Run the executable or use
`test` to build, verify and run in one step.

```sh
blade build --std=LinuxHost examples/fizzbuzz.blade -o build/fizzbuzz
build/fizzbuzz
blade verify build/fizzbuzz
blade inspect --cost --std=LinuxHost examples/fizzbuzz.blade
blade test --std=LinuxHost examples/fizzbuzz.blade
```

Look for 100 lines starting with `1`, `2`, `Fizz`, `4` and `Buzz`.
Why is line 15 `FizzBuzz`? Compare the order of the branches in `cond`.
The cost report shows a zero heap budget for `App.app`.

### 5. Unikernel: create a freestanding image

The [image builder](examples/unikernel/image.blade) assembles a 24,576-byte
boot image. Build and verify the [Linux tool](examples/unikernel/metal.blade)
that emits and inspects it. The [check script](examples/unikernel/check.sh)
checks the image and deliberately damaged copies without booting the guest.
Verifying the tool isn't a proof of the guest or the hardware it assumes.

```sh
blade build examples/unikernel/image.blade examples/unikernel/metal.blade -o build/metal
blade verify build/metal
./examples/unikernel/check.sh build
```

## Bootstrap and trust boundaries

### Reproducible builds

The [bootstrap](bootstrap/) starts with two small machine-code seeds. They
build a Lisp interpreter that runs the first compiler. That first stage
ignores proofs and purity. The [fixed-point check](bootstrap/compiler/fixed.lisp)
requires each final compiler, Dev and Release, to reproduce itself byte for
byte. It doesn't require Dev and Release to be identical.

Seed bytes: hex0 257 + asm0 1,268 = 1,525. Lisp0: 5,051 bytes.

These are executable sizes, not the size of everything you must trust.
Reproducibility can catch a compiler that changes its own output. It can't
rule out a bug reproduced in every build. You still rely on the sources,
the bootstrap tools, the checks themselves, the operating system and the
processor.

### Machine-code checks

A normal x86-64 Linux build checks control flow, call targets and stack use
against the limits in the executable. It checks supported instructions
for secret-dependent branches and addresses in functions marked `(ct)`.
Secret inputs carry dataflow restrictions even without `(ct)`. Use
`declassify` only for a value the program intends to release. A successful
`verify` doesn't measure timing, prove the executable implements the source
or show that the specification captures your intent.

A translation certificate is a separate option for a supported subset of
single-module programs. It requires explicit bounds and produces a different
format that `verify` doesn't accept. The ARM64 and Wasm32 outputs don't get
the native checks. ARM64, Wasm32 and diagnostic trace builds all require
`--unverified-target`.

```sh
blade build --certificate=build/probe.btv test/blade/nonfunc/entry.blade -o build/probe
blade trace --unverified-target examples/meter/meter.blade examples/meter/main.blade -o build/meter-trace
```

### Independent checks

To inspect compiler sizes and proof coverage, run the report and its
[controls](bench/report_driver.blade). Coverage counts proved clauses, not
functions. The source totals include the compiler, so don't add the two
rows together.

```sh
./bench/check_report.sh build
./bench/check_report.sh --check build
```

The repository also has [reference programs](test/reference/) and
[independent instruction tests](test/isa_x86_64/). These use external tools
such as Python or a C compiler to compare results with a separate
implementation. Such comparisons can expose shared mistakes in Blade's own
checks. They aren't proofs or dependencies of the bootstrap. The
[native benchmarks](bench/run_native.sh) can also compare checked Blade
programs with [C implementations](bench/ref_c/).

## Repository map

| Directory | Start here |
| --- | --- |
| [bootstrap/](bootstrap/) | Machine-code seeds and the first compiler. |
| [compiler/](compiler/) | The self-hosted compiler, command-line tools and verification code. |
| [std/](std/) | Standard library modules for collections, I/O, encodings and tests. |
| [doc/](doc/) | [Function contracts](doc/contracts.md), [proofs](doc/proofs.md), [types and resource bounds](doc/types-and-resources.md) and the [C ABI](doc/c-abi.md). |
| [examples/](examples/) | Meter, the status board, FizzBuzz and the unikernel. |
| [bench/](bench/) | Performance workloads, size reports and measurement tools. |
| [test/](test/) | Language tests, property tests, negative cases and the test runner. |

See the [grammar](grammar/blade.ebnf) for the syntax and [check.sh](check.sh)
for repository checks. The command `./test.sh --cli` checks the
[commands](test/runner/readme.commands) and runs the
[nine language tour snippets](test/runner/readme.template) and the
standalone `Job` program. These are execution tests, not proofs of the
examples or all their dependencies. The [test script](test.sh) rebuilds from the
seeds. Expect diagnostics from intentional failures and a final `PASS`.
