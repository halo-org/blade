# Function contracts

A `contract` tells a caller how to use a function. Its `fn` defines how
to compute the result. Put the types, permissions, resource limits and
logical conditions in the contract. Give the function the same name and
bind its inputs in order.

## What verification covers

`blade check` verifies the supplied modules together. `build`, `test` and
`bench` also require those proofs before publishing or running a program.
This includes private code and the modules selected by `--std`. A successful
`inspect --contracts` describes the interface. It does not certify it.

You can omit a postcondition or a separate [law](proofs.md#share-a-law-between-modules).
That leaves the corresponding behavior unspecified. Resource checks still
run. An index must be safe or checked at runtime. A `no-clauses` entry in
`check --format=sexp` is not a proof that an access can never trap. To
promise a safe read, state and prove the [index bound](proofs.md#prove-a-slice-access).

Use `--require-export-evidence` to reject exported functions that have no
postcondition. This option checks for a statement, not its usefulness.

## Specify an upper limit

Save this module as `slots.blade`. It grants at most eight slots per
request. Use the [quick start](../README.md#quick-start) to put `blade`
on your path.

```blade
(module Slots
  (export cap main)
  (import)

  (contract limit (params) (returns u64))

  (fn limit () 8)

  (contract cap (params (requested u64)) (returns u64) (uses) (ensures (<= result 8)))

  (fn cap (requested) (when (< requested 8) (return requested)) (limit))

  (contract main (params) (returns u64) (uses) (ensures (== result 0)))

  (fn main () 0)

  (test "full"
    (assert (== (cap 9) 8)))

  (test "room"
    (assert (== (cap 6) 6))))
```

```sh
blade check slots.blade
blade inspect --contracts slots.blade
blade inspect --cost slots.blade
blade test slots.blade
```

`check` verifies the contracts and resource bounds without writing an
executable. Use `inspect` to read the signatures and resource charges.
`test` verifies the program with its tests included and runs both tests.

`params` lists the inputs. `returns` gives the result type. `cap` needs no
external capabilities, so its `uses` list is empty. A simple binder like
`requested` repeats the input name without its type. Use `_` to discard
an input or a pattern to bind a record's fields in declaration order.
Contract clauses refer to the input names, not the fields you bind.

`requires` states what a caller must establish. `ensures` states what
holds on every normal return, including an early `return`. Each list is
a conjunction. An omitted list imposes no condition. In a postcondition,
`result` is the returned value and `old` refers to the value at function
entry. A write permission alone makes no promise about what changed.

Here `cap` has no precondition. The first return is below eight and the
second returns eight. Try changing the body of `limit` to `0`. The upper
limit still holds, so `check` succeeds. The test for a full allocation
fails. A proof covers the stated property, not every intended behavior.

## Decide what callers can use

The one-line contract of `limit` is enough because Blade can use this
private helper's definition to prove the bound in `cap`. Such a helper is
**transparent**. It must be pure, nonrecursive and free of loops. Blade
must also be able to translate its operations into proof terms.
An explicit `ensures`, even `(ensures true)`, makes the helper opaque.
The caller then gets only its stated postconditions.

Exported functions are opaque even to callers in the same module. To see
the difference, restore `8`, add `limit` to the export list and give its
contract `(uses)`. Now the proof of `cap` fails. Add `(ensures (== result 8))`
to the contract of `limit` to make the needed fact public.

- **Access and effects.** An exported function needs an explicit `uses`
  clause. For a private implementation Blade can infer access and effects
  from its inputs, operations and calls. Declare write permissions even
  on private helpers. The prover checks writes against the declared frame.
  A function exposed through a public contract also needs an explicit
  interface. State trust dependencies on external adapters explicitly.
- **Resources.** An export without `bounds` derives its stack and step
  limits and promises zero heap bytes. A private body without `bounds`
  can also infer heap use. In a written budget, give `steps` and optionally
  `stack` and `heap`. Omitted `stack` means derive it. Omitted `heap`
  means zero. Use `blade inspect --cost` to compare the limit with the charge,
  including callees. See [types and resource bounds](types-and-resources.md)
  for input-dependent step limits.
- **Constant time.** `(ct)` requests the native constant-time checks.
  The requirement propagates to private helpers called from checked code.
  An exported callee must declare `(ct)` itself. This checks a machine-code
  policy, not elapsed time.

## Borrow storage

A `(slice u8)` shares a view of bytes. A `(mut-slice u8)` borrows a range
exclusively. List the corresponding inputs under `read` and `write` in an
explicit `uses` clause. A `ref` is a shared read-only loan. Use `mut-ref`
for an exclusive update. Adding `write` cannot make a `ref` or `slice`
mutable. Pass `(mut-ref value)` from writable storage at the call site.

Suppose a swap needs exclusive references to elements `i` and `j` of the
same slice. Test `(!= i j)` and make the call inside that branch. The loan
checker can prove the elements disjoint there, even for indices known
only at runtime. `(<= i j)` allows equality and is not enough. For windows
starting at `i` and `j`, the first of length `n`, establish `(<= (+ i n) j)`
without overflow. The same `window` form selects ranges from arrays,
slices and their loans. It preserves the permissions of the source.
You still need valid indices and ranges. Disjointness does not imply
bounds safety.

Keep the backing storage alive until the last use of every borrowed
view. A record containing a slice does not own the bytes. Returning that
record cannot extend the lifetime of a local array. While an exclusive
view is live, use it rather than the original array to reach its bytes.
For `E024`, check both the region and the last use. Move a call inside the
guard, end the earlier borrow or pass longer-lived storage from the caller.
See the [disjointness cases](../test/blade/prover/test_dynamic_disjoint.blade)
and [slice lifetime cases](../test/blade/compiler/test_loan_migrate.blade).

A record holding only a byte read from a slice does not keep the slice
borrowed. A record holding the slice itself does, even through a nested
field or an enum payload. A pure function can update a fresh,
loan-free mutable record or use it as handler state. A handler can also
use a `mut-ref` parameter with explicit `write` permission, as in the
[first project](first-project.md#save-the-line-in-memory).

A value branch can select a byte or a record without loans. Do not rely
on it to merge loans. For example, `(let x (if p s (window s 0 1)))` can
fail with `E024` even when `s` is nonempty. Perform the read in each branch
and select the value instead.

### Pass disjoint windows to a pure function

A writable output and a read-only input can share one allocation without
sharing any elements. Save this example as `halves.blade`. The first
window ends just before index 2. The second begins at index 2.

```blade
(module Halves
  (pure)
  (export main)
  (import)

  (contract copy (params (input (slice u8)) (out (mut-slice u8))) (returns bool)
    (uses (read input) (write out))
    (bounds (heap 0) (steps (+ 64 (* 24 (len input)))))
    (ensures (implies result (<= (len input) (len out)))))

  (fn copy (input out)
    (let n (len input))
    (when (> n (len out)) (return false))
    (for i 0 n
      (invariant (<= i n) (<= n (len out)) (== n (len input)))
      (set! (at out i) (at input i)))

    true)

  (contract main (params) (returns u64) (uses))

  (fn main ()
    (let (mut data) (type (array u8 4)))
    (set! (at data 0) 65)
    (set! (at data 1) 66)
    (when (not (copy (window data 0 2) (window data 2 2))) (return 1))
    (if (and (== (at data 2) 65) (== (at data 3) 66)) 0 2))

  (test "copy first half"
    (assert (== (main) 0))))
```

Run `blade test halves.blade`. The postcondition says a
successful copy had room for the input. The test checks the two output
bytes for one input. Change the second window to `(window data 1 2)`.
Both windows still fit in the array, but now they overlap. Expect `E024`.
The arrow marks the conflicting argument. The second span marks the
shared loan. The reported byte ranges `[1, 3)` and `[0, 2)` both include
byte 1. Restore the second start to 2 before continuing.

For a runtime split, use one immutable `mid` for the end of the first
range and the start of the second. An unknown ordering is not a proof.
Do not also pass the whole parent alongside a writable window.

### Grow a collection between batches

The maps and byte ring use **unmanaged** storage. The caller owns the
backing slices. Supply disjoint replacement slices and keep them alive
while the collection uses them. Each operation checks the capacity and
shape before writing. If the shape is invalid or the live data does not
fit, the operation returns `false` without changing the collection or the
destination buffers.

| Operation | Replacement storage |
| --- | --- |
| `imap-rehash-into` | Equal nonzero lengths for entries and slots, a power of two up to 1,048,576. |
| `str-map-rehash-into` | Up to 65,536 entries and 1,048,576 key bytes. |
| `ring-grow-into` | From 1 to 65,535 bytes, enough for all unread bytes. |

On success the collection uses the new storage. Maps preserve live
bindings. The ring copies unread bytes in order, starting at index zero
even when the old contents wrapped. The replacement can be smaller than
the old capacity if the live data fits. None of these operations maps or
frees memory. All three have `(heap 0)` budgets. Their step bounds use the
lengths of the replacement slices. See the
[call forms](design-hardmode-memory.md#reuse-storage) and the
[growth tests](../test/blade/stdlib/std_collections_grow.blade).

## Share an interface

Save the following as `dispatch.blade`. The module publishes interfaces
for a scheduler. Only `main` has an implementation here.

```blade
(module Dispatch
  (export (contract Order) (contract Pick) (contract Limit) (contract Keep) Load main)
  (import)

  (contract Order (generic T) (params (x T) (y T)) (returns bool) (uses))

  (contract Pick (generic T (needs less (Order T))) (params (x T) (y T)) (returns T)
    (uses))

  (contract Limit (params (slots u64)) (returns u64) (uses) (ensures (<= result slots)))

  (contract Keep Limit (bounds (stack 64) (steps 32)) (ct) (ensures (== result slots)))

  (effect Load
    (contract available (params) (returns u64) (uses)))

  (contract main (params) (returns u64) (uses) (ensures (== result 0)))

  (fn main () 0))
```

- `(export (contract Limit))` publishes a signature, not a callable.
  `Keep` refines `Limit`. It inherits the inputs, result type, permissions
  and conditions. A refinement may add postconditions and `ct`, and add
  or tighten resource bounds. It cannot add a precondition or change the
  signature. The base must declare its own signature. It cannot be
  another refinement.
- `Pick` takes a type `T` and needs a comparison named `less`. `(Order T)`
  substitutes `T` into the reusable contract. For a one-off requirement,
  put an anonymous `contract` with `params`, `returns` and `uses` in place
  of `(Order T)`. A comparison's type alone says nothing about ordering
  laws.
- `Load` is an effect. Its operation `available` has a contract inside the
  effect. Call `Load.available` under a handler or declare `Load` in the
  caller's `uses`. A handler supplies the corresponding typed `op` body.
  Returning normally resumes the operation. An `escape` instead supplies
  the result of the enclosing `handle`. See
  [cleanup across calls](types-and-resources.md#follow-cleanup-across-calls).

`blade check dispatch.blade` verifies the postcondition of `main`. There
is no scheduling algorithm to prove. Run
`blade inspect --contracts dispatch.blade` to see which contracts have
`(goal-status signature-only)` and how `Keep` refines `Limit`.

## Call external code

For a System V import, declare a local axiom with `(extern noescape no-reentry)`
and `c-stack` and `c-steps` limits. For an axiom named `c_stats`, put
`(extern c_stats)` in the adapter's contract and repeat it as the whole
body. If you pass a callback, append its name in both places. Declare
`bounds` and include the qualified axiom under `trust` in `uses`. Build an
object with `blade build --emit=obj` and link it with the C implementation.
The C code must honor the assumptions. `blade inspect --assumptions` lists
them. See the [C ABI guide](c-abi.md) for the calling convention and the
[proof guide](proofs.md) for checking obligations.
