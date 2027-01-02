# Types and resource bounds

Use a type to state what counts as a valid value and how the program
may use it. Use a [contract](contracts.md) to state what a function may
read, change or consume and how much work it may do.

Save each example in a separate file. Follow the [quick start](../README.md#quick-start)
to put `blade` on your path. Use `blade check` to verify each program and
`blade test` to include and run its inline tests. A proof of `main` does
not establish that a test passes. The host example uses the separate
commands shown with it.

## Keep a frame within its capacity

A frame holds up to 32 bytes. Its reader divides the number of used bytes
by a group width. Two errors matter: a count larger than the buffer and
a zero width. Save this module as `frame.blade`.

```blade
(module Frames
  (export Frame Width groups main)
  (import)

  (const Capacity u64 32)

  (struct Buffer (generic (N u64))
    (bytes (array u8 N)))

  (instance Payload Buffer Capacity)

  (struct Frame
    (sealed)
    (invariant (<= self.used 32))
    (used u64)
    (data Payload))

  (type Width (u64 (where (!= it 0))))

  (contract groups (params (n u64) (d Width)) (returns u64)
    (uses)
    (ensures (== result (/ n d))))

  (fn groups (n d) (/ n d))

  (contract main (params) (returns u64) (uses) (ensures (== result 0)))

  (fn main () 0)

  (test "group count"
    (let (mut frame) (type Frame))
    (set! frame.used 12)
    (assert (== (groups frame.used (Width 3)) 4))))
```

- `Capacity` is a named size. `N` in `(generic (N u64))` is a size parameter,
  not an extra argument at runtime. `Payload` specializes `Buffer` to a
  32-byte array. Use a visible `const u64`, a size parameter, a literal or
  checked arithmetic with `+`, `-` and `*` for an array length. The result
  must be in `1..65536`. A runtime variable cannot set an array length.
- Only `Frames` can construct `Frame`, read its fields, change them or
  destructure it. Other modules can borrow, pass and return the whole value.
  `sealed` also restricts enum construction and matching. An alias does not
  grant access to a sealed representation.
- The invariant of a sealed struct refers to the value as `self`. It must
  hold for a new value, including one initialized to zero, and after updates.
  Changing the array size alone does not update the predicate. Keep the
  two limits in agreement.
- `Width` has the representation of a `u64` but excludes zero. The predicate
  calls the candidate value `it`. The compiler checks construction, including
  conversion from the base type. The division in `groups` can rely on the
  nonzero divisor. Using a `Width` as a `u64` is safe by value. Giving a
  caller a writable `u64` view would let it store zero, so that conversion
  is not allowed. Arithmetic yields a base value, not a new `Width`.

Try changing `12` to `33` in the test. Then restore `12` and change
`(Width 3)` to `(Width 0)`. In each case `blade test frame.blade`
exits with status 6 before running the test. These are proof obligations,
not hidden runtime checks. A valid element type does not by itself justify
an array index.

## Borrow a range or move a value

Use `ref` and `slice` for shared reads. Use `mut-ref` and `mut-slice` for
exclusive access. `(window data start count)` borrows `count` elements,
starting at `start`. It preserves the source's permissions. It cannot turn
read-only storage into writable storage. A loan lasts through its last use.

For example, borrow `(window data 0 mid)` and
`(window data mid (- (len data) mid))` using the same immutable split
point. The ranges do not overlap. An exclusive loan of the whole buffer
would conflict with either range. Neither loan takes ownership of the
buffer. See [borrowing storage](contracts.md#borrow-storage) for common
loan errors.

Ordinary values can be copied. A `no-copy` value can be moved but the old
binding becomes unusable. A `linear` value also needs a consumer on every
path out of the scope. A move to a new owner transfers this obligation.
Reading through a loan does not discharge it.

Save this example as `tickets.blade`. The test reserves the ticket for
cleanup and then reads its number. Removing the cleanup leaves a live ticket
at scope exit. Calling `close` a second time tries to consume it twice.

```blade
(module Tickets
  (export main)
  (import)

  (struct Ticket
    (sealed linear)
    (number u64))

  (contract close (params (ticket Ticket)) (returns unit))

  (fn close (ticket) (let (Ticket number) ticket) unit)

  (contract main (params) (returns u64) (uses) (ensures (== result 0)))

  (fn main () 0)

  (test "close on exit"
    (let ticket (Ticket 7))
    (defer
      (close ticket))
    (assert (== ticket.number 7))))
```

`close` destructures the ticket in its defining module. Its number needs
no further cleanup. No destructor runs implicitly. Once execution reaches
a consuming `defer`, do not move or overwrite the reserved value. A shorter
read loan can end before cleanup.

### Follow cleanup across calls

A reached `defer` runs once on exit from its scope. Evaluate the outgoing
value first. Run cleanups from inner to outer scope, newest first in each
scope. This includes early `return`, failed `try`, loop iterations and
`escape` to an enclosing handler. An escape unwinds the skipped call frames
up to the receiving handler. An operation that resumes its caller does not
unwind the caller. Suspending a task is not a scope exit. This mechanism
does not recover from traps. See the
[cleanup example](ergonomics.md#leave-a-scope-in-a-defined-order).

The result of a normal handler method goes back to the operation's caller.
An escape instead supplies the result of the enclosing `handle`. It may be
a record or enum. All paths that produce a result must agree on its type.
A path of type `never` cannot return a value, unlike one of type `unit`.
It does not force the other paths to return `never`.

Trace `choose-rows` in the [handler tests](../test/blade/language/test_effects_never_agg.blade).
With input `2`, `outer` records `1`, the cleanup in `leaf` records `2`,
`outer` continues with `7` and its own cleanup records `3`. With input `1`,
`Fail.abort` has result type `never`. Its handler escapes with an `Outcome`.
Both cleanups still run, but control skips `7`. The trace is `123`.

## Choose generic permissions

A container inherits restrictions from its fields, array elements and
every possible enum payload. A template that stores only an integer ID
does not inherit restrictions just because it names a type parameter `T`.
Add `(owns T)` to a struct template to inherit them without storing a `T`.

An exported plain type parameter does not accept a type marked `no-copy`,
`linear`, `secret` or `local`. For example, `(generic (T (allow linear secret)))`
admits linear and secret arguments. Permission to accept a linear type is
not permission to copy it. The compiler checks each specialization,
including private templates. It can infer a size from a bare size parameter
in an array type. If that does not determine all sizes, name the instance
and pass the sizes explicitly.

The compiler tracks qualities in a `u16` mask. `no-copy` uses bit 0 and
`linear` sets bits 0 and 1. `secret` uses bit 2 and `local` uses bit 3.
A local value, a loan of it or a closure capturing it cannot cross a thread
boundary. The two internal bits mark restrictions on byte views and ghost
values. They are not additional source markers. See the
[quality tests](../test/blade/compiler/test_type_qualities.blade) for
specializations that should compile and ones that should fail.

`view-as` is not a way around these rules. Use it only between suitable
packed integer layouts, with compatible alignment and extent. Padding,
loans, restricted representations and ownership obligations can prevent a
view even when the two types have the same size.

## Control disclosure and erase a buffer

Use `(secret T)` for a secret input. Operations on the input propagate the
restriction. A public value may become secret, but a secret value cannot
control a branch, loop bound, memory address, index or shift count. Do not
use it as an operand of division or remainder. A branchless `select` can
choose between values, but a secret condition makes the result secret too.

`(declassify x)` deliberately releases a computed value. Review release
sites with `blade inspect --assumptions`. Releasing the result does not
justify an earlier secret-dependent operation or give the caller a
writable public view of secret storage. Native checks enforce an
instruction policy. They do not measure elapsed time.

Use `(zeroize buf)` or `(wipe-bytes buf)` on writable bytes with a public
length. The compiler preserves the stores. An empty range needs no writes.
Wiping this buffer does not erase copies elsewhere or clear every register.

See the [arithmetic and wipe tests](../test/blade/compiler/test_crypto_intrinsics.blade).
`check-wipes` checks both the cleared window and the untouched bytes next
to it. The [secret flow tests](../test/blade/prover/test_secret_flow.blade)
contrast a deliberate release with a forbidden use before release.

The following operations use unsigned 64-bit words. Each returns two words.
For `adc` and `sbb`, the incoming carry or borrow `c` must be zero or one.
Both result words inherit the secrecy of the inputs.

| Call | Result |
| --- | --- |
| `(mul-wide a b)` | `WideProduct.lo` and `hi` are the low and high halves of the product. |
| `(adc a b c)` | `CarryResult.val` is the low word of the sum. `carry` is one on overflow. |
| `(sbb a b c)` | `CarryResult.val` is the low word of `a - b - c`. `carry` is one on borrow. |

## Budget a runtime-sized workspace

A fixed array is useful for a known maximum. For a size supplied at
startup, use **two-phase allocation** (Hard Mode). The host reserves
space and handles failure. The pure kernel receives typed slices, not
permission to map more memory.

Suppose the host needs `n` words of eight bytes each. Save this module
as `words.blade`. It starts with an empty workspace and checks the
mapping status before using it. The host declares `linux` and trusts
`Workspaces.mmap`. Use `--std` to make the module available.

```blade
(module Words
  (export main)
  (import Workspaces)

  (contract reserve (params (w (mut-ref Workspace)) (n u64)) (returns WorkspaceStatus)
    (uses linux (trust Workspaces.mmap) (write w))
    (bounds (heap 4096) (steps 64)))

  (fn reserve (w n)
    (when (> n 512) (return WorkspaceStatus.Invalid))
    (when (== n 0) (return WorkspaceStatus.Invalid))
    (workspace-map 0 w (* n 8)))

  (contract main (params) (returns u64)
    (uses linux (trust Workspaces.mmap))
    (bounds (heap 4096) (steps 128)))

  (fn main ()
    (let (mut w) (workspace-empty))
    (let status (reserve (mut-ref w) 512))
    (when (!= status WorkspaceStatus.Ok) (return 1))
    (if (== (workspace-size (ref w)) 4096) 0 2)))
```

```sh
blade inspect --cost --std words.blade
blade check --std words.blade
blade build --std words.blade -o build/words &&
  blade verify build/words && build/words
```

The cost report shows the resource calculation even if a separate proof
in `Workspaces` fails. An inspection does not produce an image. If a
proof fails with `E006`, no new executable is available to run.

Why does `Words.reserve` cost only 4096 heap bytes when `workspace-map`
declares 1 GiB? The first guard limits `n` to 512. Multiplication by the
literal stride 8 cannot wrap, so the request fits in 4096 bytes. Change
`(heap 4096)` to `(heap 4095)` in `reserve` to see E052. Checking the
product alone cannot tell you whether the multiplication wrapped.

You can replace both guards with
`(when (or (== n 0) (> n Cap)) (return WorkspaceStatus.Invalid))`
and declare `(const Cap u64 512)`. Reaching the call means both tests were
false. Using `and` instead does not establish the cap. Keep the size and
the cap free of assignments, aliases and shadowing.

Blade can reduce the charge at a call like this when the helper's only
allocation is one guarded `mmap` of a parameter. A literal or proved
argument ceiling can lower the charge. An unknown or larger ceiling
does not reduce the charge. Multiple allocations, repeated mappings
and recursive helpers do not qualify for this reduction. Heap counts
requests, so two 4096-byte calls cost 8192 bytes.

Use [Workspaces](../std/system/workspace.blade) to plan multiple regions.
`layout-reserve` checks rounding, alignment, byte counts and remaining
capacity. Check for `WorkspaceStatus.Ok` before using a span or mapping.
Keep `mmap` and `view-as` in the host. A successful layout is not a proof
that two loans are disjoint. See
[passing windows](contracts.md#pass-disjoint-windows-to-a-pure-function).

In a kernel, [Scratch](../std/core/scratch.blade) borrows a mutable byte
slice. Save a mark, then call `scratch-try-reserve`. On failure neither the
cursor nor the output span changes. Write with `scratch-put` and borrow
the used prefix with `scratch-bytes`. End those loans before rewinding.
A rewind changes the cursor, not the bytes. Discard spans in the released
suffix. The [memory contracts](design-hardmode-memory.md) give the setup
and reuse sequence.

Check the pure cursor on its own. Then check the test programs, which
also need proofs for their helpers. A failure there stops `test` before
any test case runs:

```sh
blade check std/core/scratch.blade
blade test --std test/blade/stdlib/std_scratch.blade
blade test --std test/blade/stdlib/std_workspace.blade
```

## Bound a scan by the input length

Save this module as `scan.blade`. Run `blade inspect --cost scan.blade`
and compare `bound` with `charged` for `Scan.total`.

```blade
(module Scan
  (export main)
  (import)

  (contract total (params (xs (slice u8))) (returns u64)
    (uses (read xs))
    (bounds (steps (+ 64 (* 16 (len xs))))))

  (fn total (xs)
    (let (mut sum) (type u64))
    (for i 0 (len xs)
      (set! sum (+ sum (at xs i))))

    sum)

  (struct Batch
    (entries (slice u8)))

  (contract total-batch (params (m (ref Batch))) (returns u64)
    (uses (read m))
    (bounds (steps (+ 72 (* 16 (len m.entries))))))

  (fn total-batch (m) (total m.entries))

  (contract main (params) (returns u64) (uses) (ensures (== result 0)))

  (fn main () 0)

  (test "two bytes"
    (assert (== (total "AB") 131))))
```

The limit is 64 steps plus 16 per byte. It bounds work, not elapsed time.
The stack limit is derived and the heap limit is zero. For a known
length of two bytes, the callee costs at most 96 steps. Charge this in
addition to the caller's own work. It is not an instruction count. The
test checks one sum. Neither the budget nor the postcondition of `main`
proves the sum correct for all inputs.

Now inspect `Scan.total-batch`. Its bound names `(len m.entries)`, the
length of the slice **at function entry**. Calling `total` with `m.entries`
substitutes this length for `(len xs)`. The charge is 68 plus 16 steps per
element, including the call. Change 16 to 15 in `total-batch` alone and
`blade check scan.blade` rejects it with E053, even though the loop in
`total` currently costs less than its published bound.

E053 shows both the declared and required expressions when a step
coefficient is too small. To charge a fixed amount for a scan, pass a
fixed array field or bind `(let n (len xs))`, guard `n` as above and pass
`(window xs 0 n)` to the scan. If the budget names `(len xs)`, Blade can
keep that entry length in the charge instead of using the cap.

Use a direct slice or mutable slice field of a struct parameter, including
one passed by `ref` or `mut-ref`. If a helper names `(len m.entries)` and
you pass your parameter `table`, budget for `(len table.entries)`. Writing
elements does not change this length. Replacing the slice or passing the
record to a function that might replace it can prevent Blade from using
the entry length. For a locally constructed record, consider passing the
slice itself to the scan.

- Without `bounds`, an export derives stack and steps and promises zero
  heap bytes. A private body without a budget can also infer heap use.
  In a written budget, omit `stack` to derive it and `heap` to permit zero
  heap bytes. State `steps` explicitly. Stack counts peak live bytes along
  a call chain. Heap counts total bytes requested.
- A step expression can use unsigned entry values and slice lengths. Use
  addition and multiplication with nonnegative coefficients. After combining
  like terms, each term may have at most two variable factors and the whole
  bound at most eight terms, including the constant. The compiler compares
  coefficients. A large constant does not in general pay for a missing
  variable term.
- A loop needs a proved trip bound. The range in `total` supplies one.
  A `decreases` expression must actually descend without wrap on continuing
  paths. Unknown costs or overflowing bounds do not justify a budget.
  To see a rejection, change the coefficient `16` to `1` and run
  `blade build scan.blade -o build/scan`.

Compare `blade inspect --cost scan.blade` with
`blade inspect --status scan.blade`. The cost report checks the budget.
The status report lists written clauses and local evidence. It can mark
a budget `[unproved]` even when the resource check succeeds. See
[checking proofs](proofs.md).

Input length can exceed 65,536 even though one fixed array cannot.
For example, a host can pass a longer slice to `Seq.count-if`,
`Bytes.find-slice` or `Text.contains`. Both searches budget for the product
of the haystack and needle lengths. The padding helpers in `FmtBuf` also
account for the requested width.

`Bytes.copy-within` moves bytes within one mutable slice. There is no
fixed byte cap. The step budget depends on the slice length. When the
destination starts after the source, Blade copies from the end so that
overlapping ranges need no temporary buffer. If either range falls outside
the slice, the function returns zero without changing the data.

For separate buffers, `Bytes.copy-bytes` takes a snapshot of at most 4096
bytes. A symbolic budget does not remove limits required by the algorithm.
`Seq.sort-by` requires at most 65,536 elements because it uses a 16-slot stack of
pending ranges.

## Distinguish stack space from copies

`blade inspect --cost` reports the peak along a call chain. A small caller
can have a high peak if a callee needs a large local frame. Follow the
`via` entries to find the call that determines the peak.

To see a stack failure, restore the original step limits in `scan.blade`.
Add `(stack 1)` inside the `bounds` of `total`. Run `blade check scan.blade`.
The native verifier reports `E008` with the declared limit, the required
peak in bytes and the location of the stack declaration. A larger step
budget cannot fix a stack failure. Restore the original bounds.

Look for `advisory` on a function in the cost report:

- `large-frame` means the local frame is at least 4096 bytes. Read
  `frame-bytes` for its size. The separate `frame` number is an identifier.
- `large-copy` marks a by-value aggregate copy of at least 1024 bytes.
  `bytes` is the largest single copy width, not a total over a loop. `at`
  gives the byte offset in the source file.

An advisory does not reject a program. If a function returns a large
record, consider initializing it in caller-provided storage instead.
Run the following command for the [batch replay](../examples/etl_pipeline/replay.blade).
Compare `Fs.mem-fs-init`, which returns a 53,904-byte record by value,
with `Fs.mem-fs-init-in`, which resets an existing file system without
that copy. The storage must still live somewhere. Inspect `ReplayEtl.main`
for the cost along the whole call chain.

```sh
blade inspect --cost --std examples/etl_pipeline/core.blade examples/etl_pipeline/ingest.blade examples/etl_pipeline/replay.blade
```
