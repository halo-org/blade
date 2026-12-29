# What Blade verifies

Run these examples from the repository root after the
[bootstrap](architecture.md). Choose the check by the question you need
answered. A successful build can still have unproved source contracts.

| Question | Command |
| --- | --- |
| What does the module expose or assume? | `audit` |
| Which clauses have evidence? | `audit --status` |
| Can I require proofs of exported contracts and struct invariants? | `audit --strict` |
| Are resource limits sufficient? | `cost` or `build --nonfunc` |
| Does the native executable pass the machine checks? | `verify` |
| Are these the replies the service should send? | [Replay a transcript](tutorials.md) and compare the bytes. |

## Read an audit

```sh
build/blade_rel audit --strict --nonfunc --std=LinuxHost examples/wc.blade
build/blade_rel audit --status test/wasm32_native/fib.blade
build/blade_rel inspect --why-unproved Fib.fib test/wasm32_native/fib.blade
```

In the first report, `App.app` has `ensures [proved] (<= result 1)`.
The result is unsigned, so the function can only return zero or one. It
says nothing about the counts printed. Read `requires` as obligations on
callers, `ensures` as promises by the function and `trust` as assumptions.

The second report marks both `Fib.fib` clauses `[unproved]`. The last
command distinguishes three reasons:

- `no-caller-evidence` for `(<= n 24)`. The report supplies no evidence
  for external callers. A Wasm host must respect the precondition.
- `uninterpreted-predicate` for `fibonacci`. The checker has no rule for
  the promised relation between the input and result.
- `resource-check-required` for the bounds. The audit did not request
  resource checks.

Missing evidence is not a counterexample. The audit mode matters.

- `--status` assumes well-typed bodies and allows missing imports. Clauses
  under `open` count as unproved.
- `--strict` requires all imports and checks concrete bodies. It exits 6 for
  unproved exported contracts or struct invariants. Private claims can
  remain unproved.
- Add `--nonfunc` on a complete native program to check
  [resource bounds](sans-io.md#check-the-storage-and-work-budgets). A
  failed resource check stops the audit. The [report](../src/direct_audit.blade)
  counts bounds separately from contract clauses. `proved_clauses` is not
  a count of fully verified functions. See the [cookbook](cookbook.md)
  for a complete example with an intentional rejection.

## Replay a proof

The [direct compiler](../src/direct_proof.blade) constructs verification
conditions for supported obligations, including guarded accesses. It checks
candidate proof steps with the [Blade kernel](../src/kernel.blade). A proof
hint or a cache hit is not a substitute for replay. The kernel checks the
goal it receives. You still rely on the compiler to translate the right
source facts and guards into that goal.

A separate build path accepts one module in a subset with explicit bounds:

```sh
build/blade_rel build --certificate=build/probe.btv test/blade/nonfunc/entry.blade -o build/probe
test -s build/probe.btv
build/probe
rc=0
build/blade_rel verify build/probe || rc=$?
test "$rc" -eq 8
```

[Main.compile](../src/main.blade) parses, normalizes, expands control flow,
checks and lowers functions to [MIR](../src/mir.blade). For each body it
[generates obligations](../src/vcgen.blade), asks the
[solver](../src/solver.blade) for proofs and checks them with the kernel.
After linking, [TVal](../src/tval.blade) checks the image against the lowered
procedures and replays the translation certificate, including the exact
image bytes. The probe runs successfully. The final `verify` intentionally
reports `E008`. It expects an ordinary native image, not the output of
this certificate path. Passing the certificate file to `verify` is not a
replay operation.

### Independent C checker

The [C proof kernel](../test/proof_kernel/) checks a separate set of
binary goals and proofs. It is a test tool, not a stage of the bootstrap.
See the [trust model](trust-model.md#what-does-the-independent-c-kernel-check)
for tool requirements, the code counted and a rejection example.

```sh
make -C test/proof_kernel check
k=build/proof_kernel/compact
"$k/kernel" 3<"$k/goal" <"$k/proof"
```

The last command passes a binary goal on descriptor 3 and a separate proof
on standard input. Success is silent with exit status zero. These are test
fixtures, not a translation certificate or a Blade proof cache. The Makefile
compares the answers with the [Blade driver](../test/proof_kernel/query.blade)
in Dev and Release on the same queries.

## Audit a native image

For an ordinary x86-64 build, [TVal](../src/tval.blade) reads the ELF header
and Blade's function directory. It checks control flow, call targets and
stack use against the recorded limits. This is not a verifier for arbitrary
ELF files or a proof that the executable implements the source.

For `(ct)` functions the constant-time check tracks which values can depend
on secrets. It rejects secret-dependent branches and memory addresses in
its instruction model. The public inputs matter. For example,
[ct_eq_bytes](../src/std/core/ct.blade) declares both lengths public. This
check neither measures elapsed time nor rules out all hardware side channels.

```sh
make -C test/elf_audit check
```

The [independent ELF tests](../test/elf_audit/Makefile) use GCC, Clang,
sanitizer runtimes and Python 3. The
[Python reader](../test/reference/test_elf_audit.py) checks ELF and
manifest fields and compares stack claims with executed fixtures. The [native C checker](../test/elf_audit/native.c) reports
`structural-only` for Blade images. Do not read this as approval of a
constant-time policy. Use the [instruction tests](backends.md#x86-64-linux)
to compare the independent x86 model with the processor.

## Reproduce a failure

```sh
./check.sh
./test.sh
./test.sh --dst
./test.sh --full
```

[check.sh](../check.sh) checks seed sizes and formatting and compares Dev
and Release audits. Each [test.sh](../test.sh) run needs `/proc` and
rebuilds from the seeds. Look for the final `PASS`. The
[full suite](../test/runner/entry/groups.cases) adds proof replay,
constant-time tests and differential fuzzing. The
[generator tests](../test/runner/check/generated.blade) compare output from
Dev, checked Release, raw Release and instrumented builds of the same
programs. They can expose disagreements but miss a bug shared by all four.

`--dst` runs deterministic simulation tests. In the
[replicated log test](../test/blade/simulation/dst_test.blade), seed 32
exposes an injected fault. The test reduces a 38-turn schedule to eight
turns and replays it. The final acknowledged count is two but the durable
count is one. The suite passes when it reproduces this expected failure.
