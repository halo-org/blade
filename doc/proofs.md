# Checking proofs

`blade prove` checks obligations from function contracts and lemmas. Ghost
code states and proves properties without running in the executable.
A proof relies on the preconditions and trust assumptions. It does not
replace testing the program or checking the native image.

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
blade prove header.blade
blade audit --prove header.blade
blade test --prove header.blade
```

`first-byte` may read the slice but may not write it. The length
precondition justifies both the read in the body and the read in the
postcondition. The named `proof` belongs to the function and contract of
the same name. Its `show` asks Blade to prove the equality in the return
context. This simple equality also follows without an explicit proof.

- `check` validates the source. It can reject a failed condition but does
  not request full proof search.
- `prove` checks the generated goals. Supply the source files together,
  including their dependencies. Use `--std` for standard modules.
- `audit --prove` also displays the public interfaces and trust dependencies.
  Use it separately from `--status` and `--strict`.
- `test --prove` requires proofs before running the tests. When there are no
  inline tests, as here, it runs `main`. Running `main` alone never exercises
  `first-byte`.

Try deleting `requires`. The source still passes `check`, but `prove` exits
with status 6 at the unguarded read. Restore the precondition before
continuing. A failed proof is not necessarily a counterexample.

Two `E006` messages distinguish where `prove` stopped:

- `proof lowering failed` means Blade could not translate the indicated
  code into a proof goal. Check the operation and its types before adding
  proof steps.
- `unproved obligation` means Blade generated a goal but could not prove
  it. Check the assumptions on that path, including bounds on arithmetic
  and the preconditions of nested calls.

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

## Reuse proofs and check the native result

Start with an empty directory. Run these commands from the repository root.

```sh
mkdir -p build/header-proofs
blade prove --cache=build/header-proofs header.blade
blade prove --cache=build/header-proofs header.blade
blade build --nonfunc header.blade -o build/header
blade verify build/header
```

The first proof run reports `(proofs (checked 4) (hits 0) (misses 4))`.
The second reports `(proofs (checked 4) (hits 4) (misses 0))`. These are
counts of obligations, not functions, files or tests. A zero count does not
prove a property. Create the directory first. Without a usable cache,
expect misses.

A cache hit saves proof search, not checking. Blade regenerates the goals.
The cache key hashes the contract, implementation, proof, dependencies,
checking policy and obligation. An opaque callee contributes its contract,
not its implementation. A transparent helper contributes its body too.
Changing an opaque body can leave caller proofs reusable, but the new body
still has to pass. [ProofKernel v2](../compiler/verification/proof_kernel.blade)
checks certificates against current obligations. Stale or damaged entries
cannot stand in for a valid proof.

`--nonfunc` requests resource and invariant checks. `verify` checks the
native image, not the source theorem. Ghost definitions and proof steps
add zero bytes to the executable. To check this example, delete just the
`proof` line, save the result as `plain.blade` and compare the images:

```sh
blade build --nonfunc plain.blade -o build/plain
blade verify build/plain
cmp build/header build/plain
```

The files are identical. A runtime `assert` is different from a proof step.
It can generate code and trap.

## Prove a lemma once

A `spec-fn` defines a pure expression for specifications and proofs. A
`ghost-fn` proves a lemma that other proofs can use. Neither is a runtime
function. Save this example as `offsets.blade` and run `blade prove offsets.blade`.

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
as `buckets.blade` and run `blade prove buckets.blade`.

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

## Prove a property of a tree

A suite is a single test result or a group of two suites. One query checks
that all tests pass. Another checks whether any test fails. Save this as
`suite.blade` and run `blade prove suite.blade`.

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
