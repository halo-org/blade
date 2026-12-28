# What Blade verifies

Run these commands from the repository root after the
[bootstrap](architecture.md). A fixed point compares compiler bytes. A proof
checks a stated obligation. A machine audit checks the emitted instructions.
None of these establishes that the specification is the one you intended.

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

In the second report both clauses are `[unproved]`. The last command
explains why. There is no caller evidence for `n <= 24`. The postcondition
uses `fibonacci`, an opaque predicate with no interpretation in this check.
Lack of evidence is not a counterexample. The bounds also lack evidence
because this audit did not request resource checks.

- `--status` assumes well-typed bodies and allows missing imports. Clauses
  under `open` count as unproved.
- `--strict` requires all imports and checks concrete bodies. It exits 6 for
  unproved exported contracts or struct invariants. Private claims can
  remain unproved.
- Add `--nonfunc` on a complete native program to check
  [resource bounds](sans-io.md). The [report](../src/direct_audit.blade)
  counts bounds separately from contract clauses. `proved_clauses` is not
  a count of fully verified functions.

## Replay a proof

The [direct compiler](../src/direct_proof.blade) constructs small verification
conditions for supported obligations, including guarded accesses. It checks
candidate proof steps with the [Blade kernel](../src/kernel.blade). A proof
hint or a cache hit is not a substitute for replay. The kernel checks the
goal it receives. You still rely on the compiler to translate the right
source facts and guards into that goal.

A separate build path accepts one module in a subset with explicit bounds:

```sh
build/blade_rel build --certificate=build/probe.btv test/blade/nonfunc/entry.blade -o build/probe
```

[Main.compile](../src/main.blade) parses, normalizes, expands control flow,
checks and lowers functions to [MIR](../src/mir.blade). For each body it
[generates obligations](../src/vcgen.blade), asks the
[solver](../src/solver.blade) for proofs and checks them with the kernel.
After linking, [TVal](../src/tval.blade) checks the image against the lowered
procedures and replays the translation certificate, including the exact
image bytes. The source-free `verify` command does not accept this format.

### Independent C checker

The [C proof kernel](../test/proof_kernel/) is a separate test tool, not a
stage of the bootstrap. Its [Makefile](../test/proof_kernel/Makefile) counts
498 nonblank lines across `kernel.h`, `kernel.c`, `replay.c` and `main.c`.
That count excludes test drivers and the rest of the compiler.

```sh
make -C test/proof_kernel check
k=build/proof_kernel/compact
"$k/kernel" 3<"$k/goal" <"$k/proof"
```

The last command passes a binary goal on descriptor 3 and a separate proof
on standard input. Success is silent with exit status zero. These are test
fixtures, not a translation certificate or a Blade proof cache. The Makefile
also compares the C checker's answers with [Blade](../test/proof_kernel/query.blade)
in Dev and Release on a shared set of queries. This does not test every
source obligation or prove either implementation correct.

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

The [independent ELF tests](../test/elf_audit/Makefile) exercise a C checker
with native images, stack and data-flow fixtures and modified images. Both
Makefile checks need tools beyond the bootstrap, including GCC, Clang,
sanitizer runtimes and Python 3.

## Reproduce a failure

```sh
./check.sh
./test.sh
./test.sh --dst
./test.sh --full
```

[check.sh](../check.sh) checks seed sizes and formatting and compares Dev
and Release audits. [test.sh](../test.sh) needs `/proc` and rebuilds from
the seeds. Look for the final `PASS`. The [full suite](../test/runner/entry/groups.cases)
adds proof replay, constant-time tests and differential fuzzing. The
[generator tests](../test/runner/check/generated.blade) compare output from
Dev, checked Release, raw Release and instrumented builds of the same
programs. They can expose disagreements but miss a bug shared by all four.

`--dst` runs deterministic simulation tests. In the
[replicated log test](../test/blade/simulation/dst_test.blade), seed 32
exposes an injected fault. The test reduces a 38-turn schedule to eight
turns and replays it. The final acknowledged count is two but the durable
count is one. The suite passes when it reproduces this expected failure.
