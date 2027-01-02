# Testing closed proof steps

Run the kernel, script and driver tests from the repository root after
bootstrapping into `build`.

```sh
for suite in proof_kernel proof_steps proof_driver; do
    file="test/blade/prover/test_$suite.blade"
    inputs=$(grep "^$file|" test/runner/project.groups | cut -d'|' -f2)
    build/blade test --nonfunc $inputs || exit 1
done
```

`CertRule.EvalClosed` (80) proves a single Boolean literal. Its polarity
specifies the expected value. A positive literal must evaluate to true and
a negative one to false. The step has no references or extra data. It
cannot assert the result of a calculation by supplying a value as evidence.

For a scripted proof, the driver can use such a step instead of requesting
an SMT leaf. An unscripted contract supplies a final assumption denying the
goal. For a closed true goal, the certificate contains this assumption,
a reflected unit of opposite polarity and a unit propagation contradiction.
The kernel checks the entire certificate against the current context in
both cases. It does not trust a successful probe by the driver.

## Boundary cases

- The term table is typed and topologically ordered. It can have at most
  512 nodes for this rule. Replay evaluates every operand reachable from
  the literal, even in an unused branch of a Boolean expression. Unrelated
  variables elsewhere in the context do not prevent reflection.
- Arithmetic uses mathematical integers with magnitude at most 2^63 − 1.
  Overflow, negative unsigned operands, operands outside a bit operation's
  width and zero divisors make the step invalid.
- Build a literal sequence with `Singleton` (41), `Empty` and `Concat`. The
  singleton element must be a Boolean or integer. Reflection checks each
  concatenation against the limit of 256 elements. It checks an index
  against the sequence length before descending to the selected element.
  Sequence lengths cannot stand in for sequence values in an equality.
- A finite conjunction is an explicit binary tree of `And` terms. At most
  255 conjunction nodes are allowed after expansion, for up to 256 cases.
  A repeated subterm contributes once per occurrence. No quantifier or
  uninterpreted call is evaluated.
- The same expansion must cost at most 4096 reductions. Each node costs one
  reduction. A sequence node costs one more to cover its visit during an
  indexed read. Replay computes these counts bottom up on the DAG without
  allocating an expanded tree.

Exceeding a limit rejects that proof step. An ordinary proof search may
still solve the same obligation with other checked rules.
