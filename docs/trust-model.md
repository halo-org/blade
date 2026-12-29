# What a Blade check establishes

The trusted computing base (TCB) depends on the claim. A reproducible
compiler, a replayable proof and a valid executable answer different
questions. None of the three shows that a program implements the intended
protocol. Use a trusted checkout on x86-64 Linux. Run the commands from the
repository root on a filesystem that allows execution.

## Does the compiler reproduce itself?

```sh
./bootstrap.sh build
wc -c build/hex0 build/asm0
cmp build/blade1 build/blade2
cmp build/blade_rel build/blade_rel0
cmp build/blade_rel build/blade_rel2
```

The two handwritten hex seeds decode to **1,525 bytes**. That is 257 for
[hex0](../seed/hex0.hex) and 1,268 for [asm0](../seed/asm0.hex). The sum
excludes [Lisp0](../lisp/lisp0.asm), the [bootstrap compiler](../boot/boot.lisp)
and the rest of the [build chain](architecture.md#two-fixed-points).
The first compiler pass does not enforce proofs or purity.

The [fixed-point check](../boot/fixed.lisp) compares Dev with its rebuild
and compares Release from Dev with Release from `blade0` and its rebuild.
It does **not** compare Dev bytes with Release bytes. The comparisons above
are silent on success. They can catch a changing build, not a mistake
reproduced by every build. You still rely on the inputs, the bootstrap
programs, the shell and utilities, the host kernel and the processor.

## Can another tool reproduce the seed encodings?

These optional tests need Python 3 with assertions enabled. The first
also needs GNU `as` and `objcopy`. Neither is a bootstrap dependency.

```sh
python3 test/reference/test_asm0_gas.py
python3 test/reference/test_lisp0.py
python3 test/reference/test_bootstrap.py
```

The [assembler comparison](../test/reference/test_asm0_gas.py) reassembles
the annotations in `asm0.hex` and compares instruction and fixup bytes.
Look for `GNU as: exact seed match`. The
[interpreter tests](../test/reference/test_lisp0.py) rebuild Lisp0, check its
dispatch table and exercise the evaluator with normal and reduced memory.
Look for `all_tests_pass=1`.

The [bootstrap test](../test/reference/test_bootstrap.py) builds in a fresh
directory with a restricted `PATH`. It compares compiler images in Python
and checks generated programs against
[reference models](../test/reference/cross_fuzz.py).
Look for `fixpoint_dev_exact=1` and `fixpoint_rel_exact=1`. This tests
specific programs. A shared error in two builds can still go undetected.

## What does a proved clause depend on?

The [direct proof path](../src/direct_proof.blade) translates a supported
claim into instructions and [verification conditions](../src/vcgen.blade).
The [Blade kernel](../src/kernel.blade) checks evidence against those
conditions. A candidate from the [solver](../src/solver.blade) or a reused
proof is not sufficient on its own. A wrong translation can still lead to
a valid proof of the wrong condition. Review name resolution, types,
preconditions, arithmetic and the exact clause being reported.

```sh
build/blade_rel audit src/std/system/linux.blade
build/blade_rel audit --status src/std/system/linux.blade
```

The first report shows the public interface and a line beginning
`trust Linux`.
The [audit code](../src/direct_audit.blade) lists declared axioms over the
module's import closure. This is an inventory, not a list of the assumptions
used by each proof. In the [Linux module](../src/std/system/linux.blade),
the `sys_read` axiom declares `(depends linux_x86_64)`. The `read` wrapper
names `sys_read` in its `uses` clause and cites it with `(by trust sys_read)`.
Audit checks that the names resolve. Blade does not prove that the running
kernel implements this ABI.

The second report marks the postconditions of `Linux.read` as `[unproved]`
despite the trust annotation. Naming an axiom does not discharge every
claim in a wrapper. This result is not a counterexample. Compare the
[audit modes](verification.md#read-an-audit) and try a
[deliberately unproved contract](cookbook.md#diagnose-a-rejection).

## What does the independent C kernel check?

The [C kernel test](../test/proof_kernel/Makefile) is a separate cross-check.
It is not linked into `blade_rel` or run for each build. Its TCB count is
**498 nonblank lines** across these four files:

| File | Responsibility |
| --- | --- |
| [kernel.h](../test/proof_kernel/kernel.h) | Goal, circuit, evidence and scratch storage limits |
| [kernel.c](../test/proof_kernel/kernel.c) | Validate small goals and check their proof steps |
| [replay.c](../test/proof_kernel/replay.c) | Check circuit refutations using resolution, difference cycles and equality explanations |
| [main.c](../test/proof_kernel/main.c) | Read the goal from file descriptor 3 and the certificate from standard input |

Run the count or the full cross-check. The latter also needs GNU Make,
GCC, Clang, a linker that supports the Makefile's flags and sanitizer runtimes.

```sh
awk 'NF {n++} END {print n}' test/proof_kernel/kernel.h test/proof_kernel/kernel.c \
  test/proof_kernel/replay.c test/proof_kernel/main.c
make -C test/proof_kernel check
```

The target compares answers on generated queries with the
[Blade query driver](../test/proof_kernel/query.blade) built in both tiers.
Look for `sanitizer_clean=1` and `projection_replay=2`.
The C count excludes the fixture generators, test harness, compiler and
host. Agreement on those inputs is not a proof that every source claim was
translated correctly or that either kernel is sound.

Try the compact checker built by that target. Keep the goal fixed and
remove the evidence. The first run accepts the generated proof. The
second rejects the empty certificate with status 1.

```sh
p=build/proof_kernel/compact
"$p/kernel" 3<"$p/goal" <"$p/proof"
rc=0
"$p/kernel" 3<"$p/goal" </dev/null || rc=$?
test "$rc" -eq 1
```

## What did the native verifier accept?

```sh
build/blade_rel build test/blade/ct/ct_verify_entry.blade -o build/ct-ok
build/blade_rel verify build/ct-ok
rc=0
build/blade_rel build test/blade/ct/ct_verify_entry.blade \
  test/blade/ct/ct_verify_branch.blade -o build/ct-bad || rc=$?
test "$rc" -eq 8
```

A normal native build checks the image before publishing it. `verify`
repeats the [native checks](../src/tval.blade) without source. They cover
the supported ELF layout, the `BLADETV1` frame directory, instruction and
branch boundaries, call targets and stack peaks against declared limits.
These checks assume the Linux syscall ABI and that writes do not corrupt
live control data. They do not establish source equivalence, general
memory safety or a bound on elapsed time. The
[independent C audit](../test/elf_audit/native.c) checks a subset.
Its `structural-only` result does not certify constant time. The
[ELF test procedure](verification.md#audit-a-native-image) also exercises
stack and data-flow fixtures independently of the native image checks.

The second build adds [a marked function](../test/blade/ct/ct_verify_branch.blade)
that branches on its argument. It fails with `E008` even though the entry
function never calls it. The `(ct)` marker selects a frame policy. The
constant-time check in `ct-scan` tracks data through supported machine
operations. It rejects secret-dependent control flow or addresses and
can also reject unsupported operations. Without source, `verify` sees
the policy in the image, not which functions the author intended to
mark. Acceptance is not a timing measurement or a guarantee about a
particular processor's microarchitecture.
