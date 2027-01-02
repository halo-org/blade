# Checking proofs

`blade check` verifies contracts, invariants and resource bounds without
writing an executable. `build`, `test` and `bench` require the same proofs.
You choose which additional properties to state. Once you state a law,
Blade must prove it, even if it is private and no caller uses it.

Ghost code describes properties and supplies proof steps without running
in the executable. A proof relies on the stated preconditions and trust
assumptions. It does not replace tests or native verification.

## Prove a slice access

Save this module as `header.blade`. Use the [quick start](../README.md#quick-start)
to put `blade` on your path.

```blade
(module Header
  (export first-byte main)
  (import)

  (contract first-byte (params (s (slice u8))) (returns u8)
    (uses (read s))
    (requires (> (len s) 0))
    (ensures (== result (at s 0))))

  (fn first-byte (s) (at s 0))

  (proof first-byte (show (== result (at s 0))))

  (contract main (params) (returns u64) (uses) (ensures (== result 0)))

  (fn main () 0))
```

```sh
blade check header.blade
blade inspect --proofs header.blade
blade inspect --assumptions header.blade
blade test header.blade
```

`first-byte` may read the slice but may not write it. The length
precondition justifies both the read in the body and the read in the
postcondition. The named `proof` belongs to the function and contract of
the same name. Its `show` asks Blade to prove the equality in the return
context. This simple equality also follows without an explicit proof.

Supply the module and its dependencies together. Use `--std` to fill in
missing standard modules. Here `check` succeeds silently. `test` finds no
inline tests, so it runs `main`. Running `main` alone never exercises
`first-byte`.

`inspect --proofs` lists declarations and proof dependencies. Both functions
show `(goal-status proved)`. The prover checks the supplied modules together.
If it cannot complete the proof, the report conservatively marks the goals
`unproved`. Run `check` to locate the failure. A contract without logical
clauses or an explicit proof shows `no-clauses`, not `proved`.
`inspect --assumptions` shows the module interface and trust dependencies.

Try deleting `requires`. Now `check` exits with status 6 at the unguarded
read. Restore the precondition. Next, remove just the `ensures` clause
of `main`. The default check succeeds, but
`blade check --require-export-evidence header.blade` rejects the missing
postcondition.
This option requires exported functions to state a guarantee. It does
not decide whether the guarantee is useful. Restore the clause before
continuing.

## Read a proof diagnostic

`E006` stops verification with exit status 6. Start at the indicated file,
line and column, even if the function belongs to an imported module.
Read the label under the source and any note that follows it.

- `proof lowering failed` means Blade could not translate the code into a
  goal. Check the marked operation and its types. Extra proof steps cannot
  translate an unsupported operation. If an opaque call already has a
  contract, try binding its result with `let` on the same control path.
- `unproved obligation` identifies a condition Blade could not establish.
  For example, deleting `requires` in `first-byte` points to `at`. With
  an empty slice, index zero is out of bounds. Restore the length check
  rather than changing the postcondition.
- `fuel exhausted` names a search or replay limit. Split a large goal
  into smaller lemmas or prove an intermediate inequality. Increasing
  the worker count with `--jobs=N` does not raise the limit.
- A `counterexample candidate` that the solver could not validate is
  not a confirmed failing input. Check the assumptions and test boundary
  values. Neither a candidate nor a search limit proves the program wrong.

`inspect --status` and `inspect --why-unproved` run the same contract prover
as `check`. They also report gaps in caller evidence and resource checks.
For example, `Header.first-byte` has no caller here. Its precondition lacks
caller evidence even though the prover establishes the postcondition under
that assumption. Inspection does not certify a build. Use `inspect --syntax`
to read a module without resolving imports, and run `check` on the complete
input to verify it.

## Prove a counted loop

For `(for i lo hi ...)` the prover saves the upper limit on entry. The
body runs while `i` is below that limit. The remaining distance from `i`
to the limit gives a decreasing measure without an explicit `decreases`.
You can omit `invariant` when the guard and index facts suffice, as in the
[first line scanner](first-project.md#prove-the-scanner). The prover reads
`'\n'` as 10, just as the program does. See [byte literals](ergonomics.md#bytes-and-mutable-locals).

State an invariant for facts that must survive each iteration, such as
how much of a destination slice has been filled. For `while`, supply both
`(invariant ...)` and `(decreases ...)` for the functional proof. Proving
termination does not by itself establish a step budget.

If `check` asks you to establish the invariant on entry, check the initial
values before the first iteration. If it asks you to preserve the invariant,
check each path through the body, including the index update. A failure
about the measure instead concerns positivity or strict decrease.

## Reuse proofs and check the native result

Start with an empty directory. Run these commands from the repository root.

```sh
mkdir -p build/header-proofs
blade check --cache=build/header-proofs --format=sexp header.blade
blade check --cache=build/header-proofs --format=sexp header.blade
blade build header.blade -o build/header
blade verify build/header
```

`--format=sexp` requests an S-expression after successful verification.
The first check reports `(proofs (checked 4) (hits 0) (misses 4))`.
The second reports `(proofs (checked 4) (hits 4) (misses 0))`. These are
counts of obligations, not functions, files or tests. A zero count does not
prove a property. Create the directory first. A missing directory can
produce misses in `check` but block a native `build` that needs to store
module interfaces.

A cache hit saves proof search, not checking. Blade regenerates the goals.
The cache key hashes the contract, implementation, proof, dependencies,
checking policy and obligation. An opaque callee contributes its contract,
not its implementation. A transparent helper contributes its body too.
Changing an opaque body can leave caller proofs reusable, but the new body
still has to pass. [ProofKernel v2](../compiler/verification/proof_kernel.blade)
checks certificates against current obligations. Stale or damaged entries
cannot stand in for a valid proof.

`verify` repeats the machine-code checks without the source. It does not
replay the proof of `first-byte`. To see that proof steps add no code,
delete just the `proof` line, save the result as `plain.blade` and compare
the images:

```sh
blade build plain.blade -o build/plain
blade verify build/plain
cmp build/header build/plain
```

The files are identical. A runtime `assert` is different from a proof step.
It can generate code and trap.

## Prove a lemma once

A `spec-fn` defines a pure expression for specifications and proofs. A
`ghost-fn` proves a lemma that other proofs can use. Neither is a runtime
function. Save this as `offsets.blade` and run `blade check offsets.blade`.

```blade
(module Offset
  (export main)
  (import)

  (spec-fn next (params (x Int)) (returns Int) (+ x 1))

  (ghost-fn expand (params (x Int))
    (ensures (== (next x) (+ x 1)))
    (unfold next x)
    (show (== (next x) (+ x 1))))

  (ghost-fn advances (params (x Int))
    (ensures (< x (next x)))
    (calc x (< (+ x 1)) (== (next x) (by expand x))))

  (contract main (params) (returns u64) (uses) (ensures (== result 0)))

  (fn main () 0))
```

Run `blade inspect --proofs offsets.blade`. The entry for `Offset.advances`
shows both `Offset.next` and `Offset.expand` as dependencies. Only the
lemma `Offset.expand` appears under `assumptions`. Its proof is checked
too. Change the conclusion of `advances` to `false` and check again. An
unused private lemma still has to hold.

`Int` is a mathematical integer. The lemma does not say that incrementing
a machine integer at its maximum gives a larger value.

1. `unfold` opens one instance of the definition of `next`. To expose the
   definition for matching applications in this proof, use `(reveal next)`
   instead. Neither exposes an opaque runtime function.
2. `calc` proves each link from the preceding expression. The first link
   proves that `x` is smaller than `(+ x 1)`. The equality link uses
   `(by expand x)`. A lemma application must establish any preconditions
   before using its conclusion.
3. As an alternative to the calculation, use `(rw expand x)` followed by
   `(show (< x (+ x 1)))`. The rewrite uses the lemma's equality from left
   to right. It must match the goal.

Other ghost types include `(Seq T)` for finite zero-based sequences and
`(Map K V)` for maps from keys to values. For sequences, justify each `at`
index against `len`. Ghost values cannot determine a runtime result,
storage layout or branch.

## Check a bucket update

Suppose a table uses 16 buckets. Which bucket does a key choose, and can
an update change a different bucket? Save the two independent lemmas below
as `buckets.blade` and run `blade check buckets.blade`.

```blade
(module Buckets
  (export main)
  (import)

  (ghost-fn low-bits (params (key u64))
    (ensures (== (& key 15) (% key 16)))
    (show (== (& key 15) (% key 16))))

  (ghost-fn keep-other (params (m (Map Int Int)) (i Int) (j Int) (v Int))
    (requires (!= i j))
    (ensures (== (map-get (map-put m i v) j) (map-get m j)))
    (show (== (map-get (map-put m i v) j) (map-get m j))))

  (contract main (params) (returns u64) (uses) (ensures (== result 0)))

  (fn main () 0))
```

`low-bits` uses the fact that 16 is a power of two. For unsigned operands
of the same width, `(& x y)` is no greater than either operand and `(| x y)`
is no smaller. Masking with one less than a representable power of two
gives the remainder for that divisor. Try replacing both occurrences of
`16` with `15`. The proof fails. More generally, the unsigned remainder for
any positive divisor is less than the divisor. This rule applies to the
actual machine value. It does not prove an earlier addition did not wrap.

`map-put` produces a new immutable map. At `i`, `map-get` now returns `v`
and `map-contains` is true. At a different key both observations are
unchanged. Delete the `requires` clause of `keep-other` and try proving it
again. The update could now target the very key being read. On an empty
map, `map-contains` is false. Do not assume `map-get` returns zero or any
other specific value for an absent key. Use `(map-empty)` where the expected
map type is known.

## Share a law between modules

A law is optional. Declare it with `ghost-fn` and export its name if
clients need it. Save this module as `sum.blade`:

```blade
(module Sum
  (export twice doubled)
  (import)

  (spec-fn twice (params (x Int)) (returns Int) (+ x x))

  (ghost-fn doubled (params (x Int))
    (ensures (== (twice x) (+ x x)))
    (unfold twice x)
    (show (== (twice x) (+ x x)))))
```

Import the module and qualify both names. Save this as `client.blade`:

```blade
(module Client
  (export)
  (import Sum)

  (ghost-fn example (params)
    (ensures (== (Sum.twice 3) 6))
    (by Sum.doubled 3)
    (show (== (Sum.twice 3) 6))))
```

```sh
blade inspect --proofs sum.blade client.blade
blade check --format=sexp sum.blade client.blade
```

Inspection lists `Sum.doubled` as an assumption of `Client.example`.
The check proves both laws. Change both occurrences of `6` in the client
to `7`. The check fails even though no function calls `example`. Restore
`6` before continuing.

## When the kernel can evaluate a goal

A closed expression has no unknown inputs. For supported Boolean and
integer operations and finite literal sequences, the proof driver can
ask the kernel to evaluate a closed goal directly. This is called
reflection. The `EvalClosed` certificate step names a Boolean literal,
not a result supplied by the prover. The kernel recomputes the value
and checks the polarity. It checks every reachable operand, even on an
unused branch of a disjunction.

This rule has limits on integer magnitude, sequence length and the number
of reductions. It does not execute general Blade code or establish a
universal claim from a few examples. See the [reflection tests and
limits](../test/blade/prover/reflection.md). Proofs that use symbolic
terms can instead require arithmetic reasoning, equalities, sequence
or map reasoning and explicit lemmas. Neither route guarantees that
every true statement can be proved.

## Prove a property of a tree

A suite is a single test result or a group of two suites. One query checks
that all tests pass. Another checks whether any test fails. Save this as
`suite.blade` and run `blade check suite.blade`.

```blade
(module Suites
  (export main)
  (import)

  (ghost-enum Suite (Case bool) (Group Suite Suite))

  (spec-fn all-passed (params (t Suite)) (returns bool)
    (decreases (depth t))
    (match t
      (case (Case ok) ok)
      (case (Group a b) (and (all-passed a) (all-passed b)))))

  (spec-fn any-failed (params (t Suite)) (returns bool)
    (decreases (depth t))
    (match t
      (case (Case ok) (not ok))
      (case (Group a b) (or (any-failed a) (any-failed b)))))

  (ghost-fn cannot-pass-and-fail (params (t Suite))
    (ensures (not (and (all-passed t) (any-failed t))))
    (decreases (depth t))
    (unfold all-passed t)
    (unfold any-failed t)
    (cases (is t Case)
      (then (show (not (and (all-passed t) (any-failed t)))))
      (else
        (by cannot-pass-and-fail (payload t Group 0))
        (by cannot-pass-and-fail (payload t Group 1))
        (show (not (and (all-passed t) (any-failed t)))))))

  (contract main (params) (returns u64) (uses) (ensures (== result 0)))

  (fn main () 0))
```

`ghost-enum` gives the two tree constructors. Each recursive definition
and the lemma declare a `decreases` measure. A recursive call needs a
strictly smaller, nonnegative measure. The depth of either child is less
than the depth of the group.

`cases` splits the proof into two branches. At a leaf, the queries reduce
to opposite Boolean values. At a group, the two `by` steps apply the lemma
to the two children selected by `payload`. Try removing the second step.
The proof of the group case fails because it lacks the fact about the
right child.

The conclusion excludes simultaneous success and failure. It does not
assert that at least one query is true. See [function contracts](contracts.md)
for how to state the guarantees callers can rely on.
