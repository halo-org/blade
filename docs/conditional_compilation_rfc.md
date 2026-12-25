# RFC: Conditional compilation by module selection

**Implemented for Direct source inspection and Linux x86-64 builds.**
A manifest selects modules before the compiler resolves names. Different
providers can import different modules and trust different axioms. No
conditional syntax is needed inside a function or declaration.

## Example: portable output

Run these commands after `./bootstrap.sh build`:

```sh
m=test/conditional/platforms.blade
build/blade_rel check --manifest "$m" --all-targets
build/blade_rel audit --manifest "$m" --row arm
build/blade_rel audit --status --manifest "$m" --target wasm32
build/blade_rel build --manifest "$m" --row native -o build/portable
build/portable
```

The [example manifest](../test/conditional/platforms.blade) includes:

```blade
(meta source App "app.blade" true)

(meta source Io "io.blade" true)

(meta source Linux "linux.blade" (target x86_64-linux))

(meta source Sys "sys_x86.blade"
  (and (target x86_64-linux) (or (mode dev) (mode release))))

(meta source Sys "sys_arm.blade" (target arm64-linux))

(meta source Sys "sys_web.blade"
  (not (or (target arm64-linux) (target x86_64-linux))))
```

[App](../test/conditional/app.blade) asks [Io](../test/conditional/io.blade)
to send `portable` and a newline. Io imports `Sys` and calls its exported
`send` function. It handles short writes and stops on zero progress. The
common contract describes acceptance of a prefix, not terminal delivery.

- [Linux x86-64](../test/conditional/sys_x86.blade) imports a small
  [Linux wrapper](../test/conditional/linux.blade) for the write syscall.
  The native executable prints `portable`.
- [Linux ARM64](../test/conditional/sys_arm.blade) describes its own
  write syscall and ABI assumption. Do not pass this file directly to
  the x86-64 backend. The syscall numbers are not interchangeable.
- [Wasm](../test/conditional/sys_web.blade) writes one byte at a time into
  a caller-provided buffer. Its trust closure names `Sys.web_buffer` and
  `Sys.Sink`, not `Linux.sys_write`. The example does not provide a host
  or a Wasm executable.

## Selection rules

Replace the list of source files for `build`, `--mode=...`, `check` or
`audit` with `--manifest FILE` and exactly one selector:

- `--row NAME` selects a declared row.
- `--target TARGET` selects a row only if exactly one row has that target.
- `--all-targets` or `--all-rows` checks or audits every row. Neither can
  produce an executable.

Put `--cache`, `--nonfunc` and `--invariants` before `--manifest` on builds.
The `audit` options `--status` and `--strict` also precede `--manifest`.
`build` requires a Release row and still runs the native image audit.
Raw `--mode=dev`, `--mode=release` and `--mode=trace` must match the row.
Raw mode never substitutes for a failed audit.

A manifest is one S1 module with empty exports and imports, one `meta rows`
and one or more `meta source` declarations. For example:

```blade
(module Choices
  (export)
  (import)

  (meta rows
    (row local x86_64-linux dev)
    (row fast x86_64-linux release (cpu avx2) (flag simd))
    (row web wasm32 release))

  (meta source Value "value.blade" true))
```

- Row names and features within each row must be unique. There is no
  default row or implicit product of options. The supported targets and
  CPU names are `x86_64-linux` (`sse2`, `avx2`, `bmi2`), `arm64-linux`
  (`neon`) and `wasm32` (`simd128`). Flag names come from the rows.
- A source declares a logical module name distinct from the manifest's
  name, a literal path relative to the manifest's directory and one
  predicate. No globbing, backslash escapes, nested manifests or host
  detection. Use `dir/name.blade` rather than
  `./dir/name.blade`. Paths must be unique and must not equal the output.
  Comparisons are lexical, not checks for symlinks, hard links or equivalent
  paths through `..`.
- Predicates are `true`, `(target T)`, `(mode M)`, `(cpu F)`, `(flag F)`,
  unary `not` and binary `and` or `or`. Both operands must be valid even
  when the first determines the result. An absent feature is false.
- Keep every matching source in manifest order. The declared module name
  must match the file. Two matches for one logical name fail even if
  their contents are identical. Every import must have one provider.
  Unimported platform-only modules may be absent. Duplicate imports and
  cycles are errors.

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
future guest, let both import `Console` and call `(call emit byte)`. The
following declarations would need a guest target. The current compiler
rejects `x86_64-multiboot2`:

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
| Separate files selected by the manifest | No grammar change. One import and axiom graph. Costs a small file for each distinct implementation. |
| File-local `(meta cfg ...)` | Parses today, but a compiler that ignores metadata can compile the wrong provider. A gate after the required axiom prefix would govern earlier forms too. |
| Per-declaration `(when-target ...)` or function metadata | Requires conditional dependencies and rules for exported types, axioms and duplicates. The single function metadata slot already carries CT and stack policy. |
| `(if (== target.arch Arch.X86_64) ...)` or `when` | Ordinary control flow checks both arms. Pruning before typing silently changes name resolution, effect checks and proof obligations. Folding after typing cannot hide unsupported syscalls. |
| Explicit statement or expression `(cfg ...)` | Makes pruning visible but needs placement, scope, result-type and coverage rules. It still cannot select imports. Defer unless small local differences justify that cost. |

For a value-only difference, select a tiny provider returning the value.
Keep ordinary `if`, `when` and `select` semantics unchanged. There is no
text substitution, arbitrary compile-time execution or target-dependent
parser.

## Compiler and verification boundaries

[Manifest](../src/manifest.blade) processes ordinary [Parse](../src/parse.blade)
nodes. It evaluates predicates in reverse preorder, producing a bit mask of
matching rows at each node. It adds no grammar productions. The source must
be smaller than 64 KiB and have at most 16,384 nodes, 8 rows, 64 sources
and 32 levels per predicate. Resolved paths must be shorter than 4,096
bytes. Each row retains Direct's ordinary source and node limits. The
[structural budget](../test/blade/contract_budgets.blade) charges for eight
complete inspections. Their scratch storage is reused, not multiplied.

[Direct](../src/direct.blade) does not open inactive files. It validates
selected imports before cache lookup, then resolves names, checks types
and runs its usual proof preflight. Manifest inspection also checks
function bodies using Direct's lowering in scratch space. It accepts
libraries without `main` and never publishes or executes the scratch image.
Use `fmt` on individual files to check canonical formatting separately.

Manifest audits report the row, selected paths, contracts and transitive
trust, including private assumptions. `--status` adds clause evidence.
`--strict` returns 6 for unproved exported clauses. Axioms remain assumptions.
Use `check --manifest FILE --all-targets` in CI. It visits every declared
row and rejects sources selected by none. Both all-row commands compare
ordered compact export headers across rows, excluding concrete bounds,
bodies and proof steps. This catches signature, constant, CT policy and
contract differences. It does not establish equivalence of private types,
aliases or the meaning of opaque specifications.

Manifest builds for ARM64 and Wasm fail rather than emitting an x86-64
binary. [Wasm32](../src/wasm32.blade) and [ARM64](../src/arm64.blade) have
separate, restricted input formats. Their original `build --target=...`
commands are unchanged. A Wasm row rejects the `linux` name and Linux
process and syscall primitives. Source inspection is not a foreign backend
validation, a general effect proof or a check of the deployment CPU.

## Cache identity

[Cache](../src/cache.blade) reserves the high profile bit in `.biface` for
manifest builds. It places a 32-byte selection digest after the ordered
dependency digests, before the header stream. The input to SHA-256 is the
manifest's SHA-256, the SHA-256 of its path and four bytes for the policy
version, zero-based row index, `--nonfunc` and `--invariants`. Together the
manifest bytes, location and index identify the row, target, mode, CPU
requirements, flags and selected paths. The profile still distinguishes
audited and raw output. Explicit file lists keep their original encoding.

Editing manifest metadata can cause a conservative miss even if selection
is unchanged. Editing an inactive provider does not. `.bproof` binds the
interface digest and exact selected source bytes. A valid different key
is a miss. A damaged pair is an error. Hits still replay the certificate.
Each path retains one sidecar pair, so alternating rows can evict each
other. [The native tests](../test/conditional/check.sh) compare cached and
uncached images and exercise row changes, proof corruption, audit isolation
and broken providers.
