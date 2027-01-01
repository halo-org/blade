# Function contracts

A `contract` tells a caller how to use a function. Its `fn` defines how
to compute the result. Put the types, permissions, resource limits and
logical conditions in the contract. Give the function the same name and
bind its inputs in order.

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
blade prove slots.blade
blade test --prove slots.blade
blade cost slots.blade
```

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
limit still holds, so `prove` succeeds. The test for a full allocation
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
  from its inputs, operations and calls. A function exposed through a
  public contract also needs an explicit interface. State trust
  dependencies on external adapters explicitly.
- **Resources.** An export without `bounds` derives its stack and step
  limits and promises zero heap bytes. A private body without `bounds`
  can also infer heap use. In a written budget, give `steps` and optionally
  `stack` and `heap`. Omitted `stack` means derive it. Omitted `heap`
  means zero. Use `blade cost` to compare the ceiling with the charge,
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

`blade prove dispatch.blade` checks the postcondition of `main`. There is
no scheduling algorithm to prove. Blade can type-check a refinement even
when `prove` cannot translate its implementation.

## Call external code

For a System V import, declare a local axiom with `(extern noescape no-reentry)`
and `c-stack` and `c-steps` limits. For an axiom named `c_stats`, put
`(extern c_stats)` in the adapter's contract and repeat it as the whole
body. If you pass a callback, append its name in both places. Declare
`bounds` and include the qualified axiom under `trust` in `uses`. Build an
object with `blade build --emit=obj` and link it with the C implementation.
The C code must honor the assumptions. `blade audit` lists them. See the
[C ABI guide](c-abi.md) for the calling convention and the
[proof guide](proofs.md) for checking obligations.
