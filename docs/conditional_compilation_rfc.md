# RFC: Conditional compilation by module selection

**Proposed, not implemented.** Put the choices in one S1 file. Select
modules **before** resolving names. A caller imports `Sys` on every
platform. The implementations can have different imports, axioms and
costs without making any of them conditional inside a function.

## Example: portable output

Today [Linux.write](../src/std/linux.blade) returns a `SysResult` and trusts
`sys_write` under the Linux x86-64 ABI. A formatter that calls it directly
inherits that dependency:

```blade
(let status (Linux.write 1 src n))
```

Instead, let `IO` import `Sys` and handle short writes, including zero
progress. A proposed library configuration, `platforms.blade`:

```blade
(module Platforms
  (export)
  (import)

  (meta rows
    (row local x86_64-linux dev)
    (row fast x86_64-linux release (cpu avx2) (flag simd))
    (row logs x86_64-linux trace)
    (row arm arm64-linux release)
    (row web wasm32 release))

  (meta source IO "std/io.blade" true)

  (meta source Linux "std/linux.blade" (target x86_64-linux))

  (meta source Sys "std/sys_linux_x86_64.blade" (target x86_64-linux))

  (meta source Sys "std/sys_linux_arm64.blade" (target arm64-linux))

  (meta source Sys "std/sys_wasm32.blade" (target wasm32)))
```

Each provider declares `(module Sys ...)` and exports the same operation.
The x86-64 provider can wrap `Linux.write`. ARM64 needs its own syscall
ABI. Freestanding Wasm can copy to a bounded buffer for the host to drain.
The common promise is acceptance of a prefix, not delivery to a terminal:

```blade
(fn send (params (src (slice u8)) (n u32)) u32
  (uses (read src) (trust Sink))
  (bounds (stack 64) (steps 64))
  (spec
    (requires (<= n (len src)))
    (ensures (<= result n) (accepted_prefix src result)))

  (body
    (return (deliver src n))))
```

`deliver` and the local `Sink` axiom are provider-specific. The numbers
illustrate header syntax, not checked costs. Each provider must account for
its actual effects and bounds. The caller now uses the same code everywhere:

```blade
(let accepted (Sys.send src n))
```

## Selection rules

The proposed CLI takes a matrix instead of a list of modules. A library
can be audited without an entry point. An application matrix must also
supply the chosen backend's entry point.

```sh
blade audit --matrix=platforms.blade --row=web
blade check --matrix=app.blade --all-targets
blade build --matrix=app.blade --row=fast -o app
```

- A matrix has empty exports and imports, one `meta rows` and one or more
  `meta source` declarations. It is data, not a linked module. Paths are
  relative to its directory. No globbing, includes, environment variables,
  host CPU detection or filename conventions. Reject duplicate paths,
  mismatched module names and outputs that overwrite inputs.
- A named row specifies one target (architecture, environment and ABI),
  one of `dev`, `release`, `trace`, and sets of CPU requirements and user
  flags. Only listed rows exist. No implicit Cartesian product or default
  row. Reject duplicates, unknown targets, incompatible CPU features and
  conflicting command options. Native `build` requires a Release row and
  remains audited. Raw `--mode` must match the row. It is never a fallback
  for a failed build.
- Each source has one Boolean predicate. Allow only `true`, `(target T)`,
  `(mode M)`, `(cpu F)`, `(flag F)`, unary `not` and binary `and` and
  `or`. Validate **both** operands, even in dead predicates. Flags are
  names introduced in rows. An absent declared flag or CPU requirement is
  false. Reject unknown names, wrong arities and arbitrary expressions.
- For each row, keep every matching source in matrix order. Two providers
  of one module are an error, even if identical. Every import must have
  exactly one provider. An unimported platform-only module may be absent.
  There is no first-match winner. Report row, module, source locations and
  conflicting or unsatisfied predicates.
- Providers of one module must agree on ordered exports, public types and
  layouts, constants, signatures, invariants, specs, capabilities and CT
  policy. Compare canonical headers with resolved names, not just spellings.
  Exclude concrete costs, bodies, proof steps and backend hints. Keep
  platform types private. Matching headers do not prove that two providers
  satisfy the same contract.

## Two more choices

**SIMD.** [RelOpt](../src/relopt.blade) already tests CPU and OS support at
runtime for selected intrinsics. Keep runtime dispatch for a binary that
must run on several CPUs. For separate builds, replace a runtime choice
such as `(if (has_avx2) (body (return (wide s))) (body (return (scalar s))))`
with two providers of `Scan`:

```blade
(meta source Scan "scan_avx2.blade" (and (and (cpu avx2) (flag simd)) (mode release)))

(meta source Scan "scan_scalar.blade"
  (not (and (and (cpu avx2) (flag simd)) (mode release))))
```

`fast` selects the first. All other example rows select the second. A CPU
requirement is a deployment assumption, including required OS state, not
proof about the build host. A flag alone cannot authorize an instruction,
remove a guard or extend the audit decoder. Reject unsupported lowering.

**Guest versus host.** [Metal](../examples/unikernel/metal.blade) is a
Linux **program that writes an image**. Its entry needs both sets of
assumptions:

```blade
(uses linux (trust Multiboot2 LongMode CR3 GDT IDT COM1 VGA Host))
```

Keep that tool intact. For driver code shared between a hosted test and a
future guest, let both call `(call Console.emit byte)`. In a separate matrix
with a hosted row and `(row guest x86_64-multiboot2 release)`:

```blade
(meta source Console "console_linux.blade" (target x86_64-linux))

(meta source Console "console_serial.blade" (target x86_64-multiboot2))
```

The guest driver trusts the port and boot environment, not Linux. The
hosted driver trusts Linux, not privileged I/O. A guest image check does
not verify the host executable or establish that a guest booted.

## Why modules rather than branches?

| Choice | Consequence |
| --- | --- |
| Separate files selected by the matrix | No grammar change. One import and axiom graph. Costs a small file for each distinct implementation. |
| File-local `(meta cfg ...)` | Parses today, but a compiler that ignores metadata can compile the wrong provider. A gate after the required axiom prefix would govern earlier forms too. |
| Per-declaration `(when-target ...)` or function metadata | Requires conditional dependencies and rules for exported types, axioms and duplicates. The single function metadata slot already carries CT and stack policy. |
| `(if (== target.arch Arch.X86_64) ...)` or `when` | Ordinary control flow checks both arms. Pruning before typing silently changes name resolution, effect checks and proof obligations. Folding after typing cannot hide unsupported syscalls. |
| Explicit statement or expression `(cfg ...)` | Makes pruning visible but needs placement, scope, result-type and coverage rules. It still cannot select imports. Defer unless small local differences justify that cost. |

For a value-only difference, select a tiny provider returning the value.
Keep ordinary `if`, `when` and `select` semantics unchanged. There is no
text substitution, arbitrary compile-time execution or target-dependent
parser.

## Compiler and verification boundaries

1. **Read all sources.** Parse and compare canonical `fmt` bytes for the
   matrix and every listed file, including inactive files. Format each
   complete AST without a target. No comments, token splicing or rewritten
   sources. Bound row count, input count and predicate depth (initially 16,
   64 and 32). Reuse scratch between files and rows. Fail on capacity.
2. **Select before binding.** Feed only selected modules to [Direct](../src/direct.blade)
   before `file` registers declarations, detects duplicate modules or picks
   `main`. Use the same selection for inspection and cache preparation.
   Inactive code cannot change an intrinsic profile, enter a proof or
   resolve a name. Keep the ordinary no-matrix path. [boot.lisp](../boot/boot.lisp)
   continues to compile unconditional compiler sources. Reject matrix use
   there rather than interpreting selection as erasable metadata.
3. **Report one trust closure per row.** Print the target, mode, CPU
   requirements, flags and selected provider paths. Run `public-view` and
   `trust-view` over the selected graph, including private assumptions.
   Enforce a target allowlist for primitive effects. Reject Linux syscalls
   on Wasm even through a transitive import. The web view must include
   its buffer and host assumptions, never `Linux.sys_write`.
   Do not hide a bad import by filtering the printed report. Report opaque
   axioms as assumptions, not facts validated by the allowlist. An audit
   is not a proof run.
4. **Check every supported row.** Unlike today's syntax-only `check`,
   `check --all-targets` must resolve, typecheck and check effects for each
   selection, compare interfaces and exercise backend validation without
   publishing artifacts. Require every source to be selected at least once.
   Reject uncovered files and unsupported rows. A single-row build does
   not typecheck inactive files or certify interface agreement. CI must
   run the matrix check and test each supported executable.
5. **Preserve proof boundaries.** Recompute VCs, call costs, loop bounds and
   `--nonfunc` checks on the selected program. Use the selected callee's
   bounds, not a maximum over alternatives. Preserve exact stage-0 CFG stack
   checks on the compiler. Native audited builds still require [TVal](../src/tval.blade)
   on the final image, including stack and CT checks. A raw build or an
   unsupported backend is not a verified result. Reject requested checks
   that a target cannot perform.

[Wasm32](../src/wasm32.blade) currently takes one import-free module.
[ARM64](../src/arm64.blade) takes an instruction list or a restricted
`run` module via linear lowering. Neither is a multi-module Direct backend.
Initially route only supported single-source selections to those writers.
The portable I/O sketch requires more backend work. Reject the guest target
until a guest writer exists. Never substitute a Linux executable.

## Cache and implementation budget

[Cache](../src/cache.blade) calls the API sidecar `.biface`, not `.bapi`.
Version its format. Hash a length-framed target key into each interface:
selection-policy version, target ABI, mode, sorted CPU and flag sets,
audit and cost policy, and effective codegen profile. Include selected
provider identity, existing header and specialization inputs, and ordered
selected dependency digests. Bind `.bproof` to that interface digest and the
exact selected source bytes. A row label alone is not a key.

A valid old key is a miss. Inactive edits still undergo syntax and format
checks but need not invalidate unrelated proofs. Keep corruption fatal and
replay every hit through the kernel. A single sidecar pair may thrash when
alternating targets. Add per-key storage only if measurements justify it.

Native first cut: **zero new productions** (33 in each LL(1)
grammar, limit 45). Budget about 600 compiler lines: 150 for rows and
predicates, 150 for input and driver integration, 200 for interface and
coverage checks and 100 for reporting and cache keys. These are estimates,
excluding tests and backend extensions. Measure no-matrix self-compile
time and image size, recheck both bootstrap fixed points and require
identical cached and uncached outputs per row.

Negative controls should include overlapping providers, an absent import,
a typo in an inactive predicate, a malformed inactive body, an uncovered
provider, a mismatched CT annotation, a web row importing Linux, a target
switch under one row name and a corrupt certificate on a cache hit.
