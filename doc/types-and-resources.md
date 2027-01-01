# Types and resource bounds

Use a type to state what counts as a valid value and how the program
may use it. Use a [contract](contracts.md) to state what a function may
read, change or consume and how much work it may do.

Save each example in a separate file. Follow the [quick start](../README.md#quick-start)
to put `blade` on your path. Pass each file to `blade check`, `blade prove`
and `blade test --nonfunc`. The last command verifies a native image and
runs its inline tests. A successful proof of `main` does not establish that
a test passes.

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
`(Width 3)` to `(Width 0)`. In each case `blade test --nonfunc frame.blade`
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

`(declassify x)` deliberately releases a computed value. Review the release
sites in `blade audit`. Releasing the result does not justify an earlier
secret-dependent operation or give the caller a writable public view of
secret storage. Native checks enforce an instruction policy. They do not
measure elapsed time.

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

## Bound a scan by the input length

Save this module as `scan.blade`. Run `blade cost scan.blade` and compare
`bound` with `charged` for `Scan.total`.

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
  `blade build --nonfunc scan.blade -o build/scan`.

Use `blade audit --status --nonfunc` on the complete program to inspect
budgets alongside proved and unproved clauses. [Checking proofs](proofs.md)
explains why a resource check, a proof and native verification answer
different questions.
