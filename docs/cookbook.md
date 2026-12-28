# Verification cookbook

Run the examples in order from the repository root on x86-64 Linux. Use a
trusted checkout. The test recipes compile and run modified programs.

## Prove a result bound

The caller must supply a counter no larger than 63. In return, `next`
must produce a value no larger than 64.

```sh
./bootstrap.sh build
cat >build/advance.blade <<'BLADE'
(module Counter
  (export next main)
  (import)

  (fn next ((n u64)) u64
    (bounds (stack 128) (heap 0) (steps 64))
    (spec
      (requires (<= n 63))
      (ensures (<= result 64)))

    (return (+ n 1)))

  (fn main () u64
    (bounds (stack 256) (heap 0) (steps 256))
    (spec
      (ensures (<= result 64)))

    (return (next 63))))
BLADE
build/blade_rel fmt build/advance.blade | cmp - build/advance.blade
build/blade_rel audit --strict --nonfunc build/advance.blade
build/blade_rel build --nonfunc build/advance.blade -o build/advance
build/blade_rel verify build/advance
rc=0
build/advance || rc=$?
test "$rc" -eq 64
```

Check for three proved clauses, six proved bounds and no unproved items.
At the call, 63 satisfies `requires`. In the body, adding one to any
admitted input cannot wrap and yields at most 64. The caller can use
`ensures` to establish its own result bound. This contract would also
admit `(return n)`. The exit status tests one exact result, not all inputs.
See the [trust model](trust-model.md) for the limits of `verify`.

## Tighten budgets from callees to callers

```sh
build/blade_rel cost build/advance.blade
sed -e 's/(stack 128)/(stack 64)/' -e 's/(steps 64)/(steps 8)/' \
  build/advance.blade >build/tight.blade
build/blade_rel cost build/tight.blade
build/blade_rel audit --strict --nonfunc build/tight.blade
```

Compare the `bound` with `peak` for stack bytes and `charged` for steps.
`spare` is the margin. In this build `next` peaks at 16 bytes and costs
five steps. The new limits of 64 bytes and eight steps leave some margin.
These are compiler costs, not timing measurements.

Look at the `via Counter.next` path for `main`. It charges the declared
step limit of `next` once (`repeat 1`). Reducing that limit from 64 to
eight reduces the charge to `main` from 68 to 12. Its `inferred` cost
stays at nine. Do not budget from `inferred` alone. Recheck callers when
a callee's bounds change, and recheck stack peaks after code changes.

## Diagnose a rejection

Each command edits a fresh copy and checks the expected exit status.
Read the diagnostic before changing the contract.

```sh
reject() {
  sed "$2" build/advance.blade >build/change.blade
  rc=0
  build/blade_rel build --nonfunc build/change.blade -o build/change || rc=$?
  test "$rc" -eq "$1"
}
reject 4 's/export next main/export next/'
reject 6 's/(next 63)/(next 64)/'
reject 6 's/(+ n 1)/(+ n 2)/'
reject 8 's/(stack 128)/(stack 1)/'
reject 53 's/(steps 64)/(steps 1)/'
reject 24 's/(return (+ n 1))/(let x n) (set! x 1) (return x)/'
reject 43 's/(import)/(import) (fn poke ((s (slice u8))) u64 (bounds (stack 64) (steps 64)) (when (> (len s) 0) (set! (at s 0) 1)) (return 0))/'
```

| Code | What failed here | What to check |
| --- | --- | --- |
| E004 | `main` is not exported | Export the entry function in the module header. |
| E006 | `Unproved VC: requires main` or `Unproved VC: ensures next` | Check the call argument for `requires`. For `ensures` try the largest allowed input in the body. |
| E008 | The native stack peak exceeds one byte | Compare the stack report with the frame limit. This code also covers other image failures. |
| E053 | One step is insufficient | Inspect charged steps before lowering a bound. |
| E024 | `set!` targets an immutable local | Avoid reassignment or bind `(let (mut x) n)`. |
| E043 | `poke` writes through a read-only slice | Pass writable storage as `(mut-slice u8)` and declare `(uses (write s))`. A length check alone cannot grant write access. |

A failed verification condition can print `Unproved VC` without a numeric
label. An unsupported predicate can instead appear as `[unproved]` in a
successful status report. Compare these two audits of the same source:

```sh
sed 's/(ensures (<= result 64))/(ensures (promised result))/' \
  build/advance.blade >build/opaque.blade
build/blade_rel audit --status build/opaque.blade
rc=0
build/blade_rel audit --strict build/opaque.blade || rc=$?
test "$rc" -eq 6
```

Both exported postconditions are unproved. The strict audit reports
`error[E006]`. Replace the opaque promise with a property the kernel can
check, not a weaker property chosen only to pass the audit.

## Add a guard control for Dev and Release

A guard control tests that a proof depends on a specific body check.
Find this existing row in [guards.cases](../test/runner/guards.cases).
Do not append it twice.

```text
src/lex.blade##Lex.matches-word#(implies result (== (len text) (len word)))#(!= (len text) count)#(== (len text) count)
```

In [matches-word](../src/lex.blade), different lengths force an early
`false`. Reversing that guard removes the reason a `true` result implies
equal lengths. To test another guard, append one line with six fields
separated by `#`:

1. Give the subject's path relative to the repository root.
2. List dependency files separated by spaces. Keep the empty field if
   there are none.
3. Name the target as `Module.function`. Prefix it with `private ` for
   a private function.
4. Copy the exact postcondition expression from the audit. For a loop,
   prefix the invariant expression with `invariant `.
5. Choose a unique literal fragment in the function body.
6. Replace it with a well-formed change that breaks the proof. Leave the
   contract intact.

The [runner](../test/runner/projections.blade) edits a scratch copy. It
runs `audit --status` on both versions with Release and Dev. Both tiers
must agree on exit status, output and diagnostics. Normally the original
clause must be `[proved]` and the changed one `[unproved]`, both with
exit status 0. If the change instead fails a verification condition,
prefix the target with `strict ` before any `private ` prefix. This expects
status 6 on the changed copy without changing the audit flags. For a
loop, `strict ` checks the step and `entry ` checks entry instead.

Run the projection suite alone. Each new row increases `guard_controls`
by one. Use a fresh workspace for each plan. The subshell limits the
cleanup trap to this run.

```sh
(
  set -e
  . ./test/blade/check_common.sh
  check_workspace build/guide.XXXXXXXX
  build_entry build "$d/entry"
  "$d/entry" plan "$d" '' >/dev/null
  "$d/runner" projections "$d/projections"
)
```

## Run two mutation shards

Use the same [test helpers](../test/blade/check_common.sh) to build the
[mutation plan](../test/runner/entry/plan.blade) without running every
group. Inspect the plan for exact names. `self2_lex-1` selects `lex-1`
from [compiler wave 2](../test/mutation/compiler/wave2.cases).
`mutate_resp` selects `resp` from the
[library campaign](../test/mutation/campaign.cases).
The final empty argument occupies the Node path slot. Neither shard uses it.

```sh
(
  set -e
  . ./test/blade/check_common.sh
  check_workspace build/guide.XXXXXXXX
  build_entry build "$d/entry"
  "$d/entry" plan "$d" --mutations
  "$d/entry" group "$d" self2_lex-1 --mutations ''
  "$d/entry" group "$d" mutate_resp --mutations ''
)
```

Read the per-edit results and separate proof kills from test kills.
An equivalent edit is not a kill. Investigate unexpected survivors
before changing the expected counts in the case files.
