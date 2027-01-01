# Canonical compiler migration map

The migration is complete. Every module-level function in the compiler,
standard library and examples has a separate contract. A shared loan is
read-only. Use `mut-ref` for an exclusive reference and `window` to
borrow a range. See [function contracts](contracts.md) and
[types and resource bounds](types-and-resources.md).

Check the current checkout for unconverted declarations:

```sh
python3 -B tools/migrate_contracts.py --check compiler std examples test \
  bench grammar/examples examples/derive_config/*.derive
```

The tool checks declarations, not access to borrowed storage or source
text embedded in strings. Run the compiler and the tests for those checks.

## Completed migration plan

The rest of this document records the work plan for revision `118a4316`.
Use that snapshot to reproduce the counts, failures and examples below.
The tables are not counts for the current checkout.

On that snapshot, converting the headers of all 69 compiler modules
together produces a byte-identical Stage 1 image. Both `blade check` and
`--internal-dev` then stop with E024 at `w.data` in
`Direct.fresh-workspace`. The assignment stores a mapping through an alias
to a local record. Changing `ref` to `mut-ref` alone does not make that
store legal. The work list below groups the affected data and callers.

## Inventory

| Tree | Tracked paths | Blade files | Files to convert | Inline fn | Paired fn | ref inputs | Writable ref | mut-ref inputs |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| compiler | 69 | 69 | 69 | 3096 | 16 | 2420 | 1254 | 290 |
| std | 97 | 96 | 78 | 1204 | 220 | 517 | 261 | 165 |
| examples | 80 | 59 | 36 | 211 | 170 | 105 | 50 | 66 |
| test | 1325 | 708 | 682 | 5556 | 101 | 2951 | 2606 | 156 |
| Total | 1571 | 932 | 865 | 10067 | 507 | 5993 | 4171 | 677 |

Count tracked `.blade` files under these four roots. Parse each module with
[the migration tool](../tools/migrate_contracts.py). Count a top-level `fn`
as inline if no same-module contract has its name. Count a file once if
it contains such a function or an effect with an inline `op`. Leave local
functions and handler bodies out. For parameter counts, visit each top-level
contract and each inline signature once. Count a `ref` as writable only if
the signature explicitly lists its binder under `uses` / `write`. Do not
expand aliases, refinements or inferred access. These are interface edits,
not a count of writes executed at run time.

Also review 69 inline effect operations, 46 four-item `needs` forms and 135
module axioms. Keep the trust and ABI conditions on each axiom. A grammar
pass does not check them. Source strings are separate work. For example,
1770 string literals in test modules contain a function head. Another 303
tracked test paths without the `.blade` extension mention functions,
operations, requirements or reference windows. These are search hits, not
necessarily inline signatures.
Include both `examples/derive_config/*.derive` inputs. Preserve
the expected diagnostic of each negative case rather than converting it
into an earlier parse failure.

## Compiler work list

The first four numbers count inline functions (**F**), `ref` inputs (**R**),
the writable subset (**W**) and writable `ref Driver` inputs within W (**D**).
**L** counts body bindings of the form `(let ... (ref ...))`, not just the
ones that mutate. **V** counts body `view-as` forms. **X** counts targets in
V containing a loan, boolean or enum, including nested fields. Neither
column includes specifications. Check sources and padding separately.

For the last column, convert the compiler as one linked batch in scratch
space. For each file run `build/blade check` with just its converted copy
first, then the **original** other 68 files in bytewise path order. This
exposes caller constraints that disappear behind the workspace failure in
a single run. A qualified site names another file that failed first.
All failures were E024. A pass (6 files) applies only to this mixed check,
not to strict read-only enforcement or a release build.

| File under compiler, without .blade | F | R | W | D | L | V | X | First result and site |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| `analysis/check` | 54 | 12 | 5 | 0 | 37 | 1 | 0 | overlap index-tree |
| `analysis/comptime` | 37 | 30 | 25 | 0 | 19 | 0 | 0 | overlap local |
| `analysis/direct_async` | 18 | 28 | 20 | 12 | 7 | 0 | 0 | arg capture |
| `analysis/direct_comptime` | 21 | 21 | 18 | 9 | 5 | 3 | 0 | order input |
| `analysis/direct_context` | 122 | 89 | 16 | 11 | 10 | 6 | 0 | overlap intern |
| `analysis/direct_cttypes` | 22 | 31 | 8 | 2 | 10 | 0 | 0 | result layout-value |
| `analysis/direct_effects` | 115 | 134 | 57 | 32 | 37 | 11 | 1 | arg suggest-module |
| `analysis/direct_generics` | 64 | 45 | 16 | 16 | 2 | 2 | 0 | arg generic-fail |
| `analysis/direct_loans` | 114 | 140 | 58 | 25 | 15 | 0 | 0 | order declared-mode |
| `analysis/direct_match` | 17 | 15 | 7 | 7 | 3 | 0 | 0 | arg missing-variants |
| `analysis/direct_providers` | 12 | 12 | 7 | 3 | 2 | 2 | 2 | order closed-row |
| `analysis/direct_sources` | 80 | 71 | 54 | 15 | 25 | 11 | 1 | arg check-ghosts |
| `analysis/direct_static` | 95 | 52 | 33 | 33 | 9 | 1 | 0 | order atom |
| `diagnostics/diag` | 58 | 10 | 6 | 0 | 7 | 0 | 0 | store scan-character |
| `diagnostics/direct_query` | 25 | 21 | 16 | 16 | 2 | 3 | 0 | order separation-gap |
| `diagnostics/inspect` | 2 | 0 | 0 | 0 | 1 | 0 | 0 | pair describe-module |
| `diagnostics/mutate` | 27 | 19 | 10 | 0 | 9 | 0 | 0 | store record |
| `driver/arena` | 13 | 5 | 2 | 0 | 0 | 0 | 0 | rebind arena-map |
| `driver/main` | 20 | 8 | 8 | 0 | 6 | 21 | 3 | rebind compile |
| `driver/manifest` | 18 | 12 | 5 | 0 | 8 | 0 | 0 | order validate-row |
| `driver/prove_cmd` | 26 | 45 | 12 | 3 | 5 | 15 | 4 | store key-for |
| `driver/run_cmd` | 24 | 10 | 4 | 0 | 2 | 8 | 1 | order temp-directory |
| `driver/session` | 10 | 4 | 3 | 0 | 0 | 2 | 0 | overlap store-proof |
| `optimization/direct_registers` | 21 | 19 | 5 | 5 | 3 | 0 | 0 | order binary-leaf |
| `optimization/mir` | 20 | 17 | 12 | 0 | 15 | 0 | 0 | overlap emit-inst |
| `optimization/opt` | 10 | 4 | 4 | 0 | 13 | 0 | 0 | overlap inline-small |
| `optimization/relopt` | 12 | 11 | 11 | 0 | 0 | 0 | 0 | order bind |
| `syntax/expand` | 17 | 23 | 18 | 10 | 5 | 0 | 0 | arg named-part |
| `syntax/fmt` | 15 | 8 | 6 | 0 | 6 | 0 | 0 | overlap emit |
| `syntax/lex` | 18 | 0 | 0 | 0 | 0 | 0 | 0 | origin check.index-tree |
| `syntax/normalize` | 37 | 15 | 15 | 0 | 27 | 2 | 0 | overlap plan-control |
| `syntax/parse` | 10 | 3 | 1 | 0 | 1 | 0 | 0 | origin check.branch-type |
| `syntax/patterns` | 35 | 28 | 18 | 0 | 7 | 0 | 0 | store append |
| `targets/arm64` | 85 | 64 | 56 | 0 | 13 | 20 | 0 | order finish-elf |
| `targets/direct` | 170 | 168 | 139 | 113 | 9 | 6 | 0 | arg write-type |
| `targets/direct_build` | 53 | 69 | 52 | 31 | 19 | 66 | 8 | rebind fresh-workspace |
| `targets/direct_calls` | 9 | 7 | 3 | 3 | 1 | 0 | 0 | order extern-call |
| `targets/direct_fragments` | 19 | 14 | 11 | 9 | 2 | 23 | 0 | rebind open-archive |
| `targets/direct_image` | 13 | 7 | 6 | 6 | 0 | 7 | 0 | overlap mark-site |
| `targets/direct_loops` | 8 | 11 | 6 | 4 | 0 | 0 | 0 | arg named-function |
| `targets/direct_patterns` | 21 | 16 | 4 | 4 | 3 | 0 | 0 | order local-projection |
| `targets/elf64` | 5 | 5 | 4 | 0 | 6 | 0 | 0 | overlap prepare |
| `targets/wasm32` | 150 | 107 | 60 | 0 | 22 | 10 | 2 | order close-section |
| `targets/x64` | 24 | 26 | 22 | 0 | 6 | 0 | 0 | overlap encode-step |
| `verification/cache` | 20 | 3 | 2 | 0 | 10 | 14 | 0 | order transfer |
| `verification/direct_audit` | 89 | 46 | 30 | 25 | 6 | 0 | 0 | arg send-output |
| `verification/direct_proof` | 126 | 124 | 86 | 75 | 16 | 2 | 0 | order discharge |
| `verification/direct_proof_order` | 82 | 93 | 51 | 25 | 6 | 5 | 1 | overlap direct-candidate |
| `verification/direct_proof_post` | 47 | 44 | 22 | 22 | 0 | 0 | 0 | arg proof-error |
| `verification/direct_resources` | 65 | 64 | 32 | 20 | 8 | 2 | 0 | order check-tags |
| `verification/dpll` | 36 | 14 | 0 | 0 | 0 | 0 | 0 | pass |
| `verification/euf` | 58 | 18 | 0 | 0 | 0 | 0 | 0 | pass |
| `verification/ghost_bundle` | 31 | 28 | 11 | 0 | 0 | 0 | 0 | pair ghost-bundle |
| `verification/ghost_check` | 117 | 110 | 39 | 0 | 0 | 0 | 0 | pair ghost-check |
| `verification/kernel` | 47 | 7 | 0 | 0 | 34 | 0 | 0 | pair verify |
| `verification/parallel_prove` | 13 | 1 | 0 | 0 | 2 | 17 | 2 | cast header |
| `verification/proof_cache` | 20 | 12 | 5 | 0 | 0 | 7 | 0 | origin prove_cmd.analyze |
| `verification/proof_driver` | 78 | 90 | 62 | 0 | 1 | 0 | 0 | overlap intern |
| `verification/proof_kernel` | 41 | 45 | 2 | 0 | 11 | 2 | 0 | arg parallel_prove.replay |
| `verification/proof_steps` | 41 | 64 | 26 | 0 | 0 | 0 | 0 | store prove-steps |
| `verification/prove_session` | 20 | 12 | 7 | 0 | 1 | 11 | 0 | rebind address |
| `verification/seq_theory` | 44 | 8 | 0 | 0 | 0 | 0 | 0 | pass |
| `verification/simplex` | 32 | 18 | 0 | 0 | 0 | 0 | 0 | pass |
| `verification/smt_core` | 61 | 71 | 1 | 0 | 0 | 0 | 0 | store smt-context |
| `verification/solver` | 20 | 2 | 0 | 0 | 1 | 0 | 0 | pair solve |
| `verification/tval` | 94 | 47 | 35 | 0 | 51 | 18 | 3 | order target |
| `verification/vcgen` | 12 | 0 | 0 | 0 | 4 | 0 | 0 | write main.verify-body |
| `verification/vcgen_lower` | 108 | 50 | 0 | 0 | 0 | 0 | 0 | pass |
| `verification/vcgen_ssa` | 48 | 13 | 0 | 0 | 0 | 0 | 0 | pass |

### Resolve the first failure

- **order** (17). Compute a scalar argument before borrowing the earlier
  argument. For example, bind `second-index d` before `declared c ...` in
  `DirectComptime.input`. Preserve evaluation order for effectful arguments.
  Check again after both signatures are canonical. `DirectLoans.arguments`
  treats a nested call through an inline signature conservatively.
- **arg**, **origin**, **result** (11, 3, 1). Supply a known backing input
  through the whole chain. Convert the producer with its callers. In
  particular `DirectContext.word` returns a window into `c.source`. Separate
  the node lookup from a window helper taking the source slice, start and
  size. Do not return an alias to a local copy.
- **store**, **rebind** (6, 5). Construct the record at the backing owner,
  or pass a shorter-lived window to the operation. `install-local`,
  `set-shared` and `installs-slice` check different source and destination
  shapes. A known input and a field assigned through an alias are not
  interchangeable. A retained view must never outlive its owner.
- **pair** (5). Audit multi-input `disjoint` clauses. `separate-parameters`
  requires two distinct loan parameters with at least one writer. Spell
  out the required writable pairs. If a proof also needs separation between
  readers, establish it independently or refactor the data flow. Two
  shared inputs do not imply separation.
- **cast** (1). Replace the raw descriptor view in `ParallelProve.header`.
  **write** (1). Fix the caller in `Main.verify-body`, not just `Vcgen`.
- **overlap** (13). Distinguish sibling fields from a live borrow of the
  whole owner or of the same field as described below.

### What field splitting and moves can solve

Five first conflicts have different field paths. Retest these with the
field-sensitive loan checker before changing the algorithms. Access to
separate payloads also needs distinct backing storage. Different descriptor
slots alone do not prove separation.

| Site | Live field | Other access |
| --- | --- | --- |
| `Mir.emit-inst` | `m.facts` | `m.code` |
| `Opt.inline-small` | `p.plan` | `p.code` |
| `X64.encode-step` | `p.plan` | `p.code` |
| `DirectImage.mark-site` | `c.relocs` | `c.out.error` |
| `DirectProofOrder.direct-candidate` | `c.goals` | `c.cert` |

The other eight need more than sibling paths. `Check.index-tree`,
`DirectContext.intern` and `Session.store-proof` access the same array or
slice twice. Prove index or window separation, or copy scalar data and end
the first loan. `Comptime.local`, `Fmt.emit`, `Normalize.plan-control`,
`Elf64.prepare` and `ProofDriver.intern` call a whole-owner helper while
holding part of its input. Narrow the helper or finish the borrow first.

The planned single-use rule can move a local borrowed record into
its sole consumer. It must move the original loan origins too. It cannot
copy a driver for repeated use. The by-value `seed Driver` parameters in
`Expand.expand-sources` and `Direct.serve`, plus the per-row copy in
`build-core`, need a shared **configuration** and one mutable workspace.
Copy only plain options and counters. Reset row state explicitly, retaining
only the tables required by the revision protocol. Never use the source of
a move again or return a moved view over stack storage.

## Driver interfaces

`DirectContext.Driver` has 94 fields. Keep the 62 scalar fields separate
from the 27 mutable slices, four shared slices and `out` reference. The
following partition assigns each borrowed field to one interface. These
are proposed boundaries, not new names in the compiler. Keep one backing
owner per region. Pass individual slices or references to helpers that
need only one field. A record for a phase must borrow just its own fields,
not contain another full driver.

| Interface | Current fields | Boundary |
| --- | --- | --- |
| Source and index | `source files nodes module-id symbol binding names decl` | Ingest, expand, bind. Let lookups read source and indices without borrowing the emitter. Keep writes to syntax tables explicit in normalization and elaboration. |
| Analysis scratch | `values pc locals proof-code goals cert scratch` | Reuse only at phase transitions. Finish loan analysis before reusing `pc` entries for code offsets. Split read-only goals from writable certificates. |
| Output | `out calls relocs evidence` | Pass a writable `Buffer` separately to emitters. Use counts for available relocation and evidence space. Do not pass an owner alongside its writable field. |
| Elaboration and lookup | `flow catches visibility import-masks` | Separate effect and plain-module paths. Keep the visibility slices read-only after construction. |
| Options and accounting | `cache-dir release-gate memo profiles costs charges loops` | Keep the two strings shared. Pass only the active cache range and the selected accounting tables. |
| Session | `tapes string-log` | Borrow the selected revision and archive pages for one rebuild. End the borrow before swapping revisions. |

Of 1022 `ref Driver` inputs, 536 have explicit write access. Another 123
writable inputs are `ref Buffer`. Start at writers such as `X64.byte`,
then update their callers and local bindings. Keep `kind`, `next` and
other readers shared. In particular do not turn every `ref` at a call site
into `mut-ref`. Prove a narrower row if a declared writer only reads.
Otherwise change both the signature and the source of each write loan.

Check the seven stored `ref` fields as well. The three output references
are `Driver.out`, `AState.out` and `Wasm.out`. Split the writable sink away
from the state that readers share. In `DirectSources.Lowering` do the same
for `error`. In `ProofDriver.Work` keep `source` shared and give updates to
`query` and `plan` separate exclusive inputs. In `ProofDriver.intern` do
not keep `s.query` live across `fail s`. Return the status or update just
the error fields.

### Build the workspace once

`Direct.fresh-workspace` is in
[direct_build.blade](../compiler/targets/direct_build.blade). Its 17
successful `take-space` calls use exactly 101833020 bytes. Offsets are in
bytes, not element indices. There is no extra region for `calls`.

| Destination | Start | Bytes | Destination | Start | Bytes |
| --- | ---: | ---: | --- | ---: | ---: |
| source | 0 | 8388608 | locals | 51402752 | 32768 |
| files | 8388608 | 6144 | cert | 51435520 | 32768 |
| nodes | 8394752 | 20971520 | scratch | 51468288 | 32768 |
| module-id | 29366272 | 4194304 | values | 51501056 | 33554432 |
| symbol | 33560576 | 4194304 | relocs | 85055488 | 4194304 |
| binding | 37754880 | 4194304 | tokens | 89249792 | 12582912 |
| names | 41949184 | 1048576 | proof-code | 101832704 | 216 |
| decl | 42997760 | 16384 | goals | 101832920 | 100 |
| pc | 43014144 | 8388608 | | | |

1. Move the mapping and length check to the owning scope in `build-core`.
   Preserve the empty-output and mapping failure paths (status 9). Keep
   one allocation. If a cursor is needed, have it return checked offsets
   and lengths, not a writable slice tied to a repeatedly borrowed cursor.
2. Construct local phase records from disjoint windows at the owner.
   Do not first borrow a zeroed record and then assign through `w.data` or
   `c.nodes`. A canonical probe using a checked 8192-byte mapping accepted
   `(let (mut pair) (Pair (window arena 0 4096) (window arena 4096 4096)))`
   and a call through `(mut-ref pair)` in both verified tiers. Passing
   overlapping windows to a writer, installing a window through a local
   alias, and writing the parent before the last use of `pair` each failed
   with E024. Use the same owner pattern in `read-plan` and the cost path.
3. Keep offsets in bytes until a checked typed view is available. Retain
   the original capacities, alignment, stack, heap and steps checks.
   `files` and `locals` need representation changes before the construction
   above can apply. Do not treat the mapping as initialized descriptors.

### End each loan before reusing bytes

- **Tokens.** Keep `tokens` exclusive during lexing. After the last parse,
  `DirectEffects.link-space` selects bytes `[262144, 1310720)` for `Evidence`
  during elaboration and `Fixup` during emission. Construct `calls` only
  after the evidence loan ends. For the effects path, `prepare-modules`
  also takes jobs at 0, catches at 1310720, pending work at 1311744 and
  flow at 2097152. `infer-uses` also uses flow and the first 64 words.
  Do not keep a second full token view. In the non-effect multi-file
  build, `index-visibility` uses bytes `[1310720, 1312768)` for masks and
  `[6291456, 7340032)` for flags. The build report starts at 7340032.
- **Inspection.** `inspect-row` can receive `tokens` and its own byte view
  as `marks`. Pass the owner once. Reserve the inspection window starting
  at byte 1572864 (word 196608), including the saved declarations, across
  `prepare-modules`. Borrow the report tail separately. For `start-report`,
  clear the chosen range directly instead of `start-report c c.evidence`.
  `DirectAudit.clause-view` also uses the prefix of `relocs` for evidence.
  Select one role at a time.
- **Analysis.** `infer-uses` overlays `UseNode` on `values`. Finish clearing
  the scratch before borrowing the graph. In `ProveCmd.finish-ghosts`,
  replace `raw.files` and `raw.source` copies with explicit inputs to
  `recover`. Split `values` into two 9175040-byte node buffers and a
  14680064-byte fact region. In `prove-loaded` split `nodes` at `n` and
  pass the checked prefix and scratch separately. Do not hold an alias to
  the unsplit parent across the call.
- **Assembly and replay.** Use lengths or phase parameters instead of
  replacing `memo` with an empty slice and restoring it in `emit-wide` and
  `DirectProof.inv-pass`. Apply the same rule to `relocs` and `tapes` in
  `assemble`, and `string-log` in `DirectFragments.save-fragments`. Separate
  `revision.tapes` from revision metadata in `rebuild`. Pass a no-pages or
  no-checks mode instead of borrowing even a zero-length field alongside
  its owner. In `serve` swap the roles of the two revision buffers with
  an index, not overlapping mutable descriptors.

### Replace non-integer views

Of 298 executable `view-as` sites, 28 have structurally unsuitable targets
in this snapshot. This is a field-type screen, not a proof of safety for
the other 270. Check the source type, padding, alignment and length too.

| Target issue | Types and site counts | Replacement |
| --- | --- | --- |
| Embedded loans (11) | `CacheEntry` 1, `Header` 1, `Proc` 1, `ProofTape` 1, `Provider` 3, `ProviderHeader` 2, `SourceFile` 1, `Work` 1 | Use typed storage or integer spans into a separately retained owner. Preserve the source identity as well as the range. |
| Restricted values (17) | `bool` 2, `Evidence` 1, `GhostFact` 3, `Local` 1, `Mutation` 2, `OrderFrame` 1, `PeakVisit` 3, `SavedTree` 1, `Step` 1, `WProc` 1, `WSlot` 1 | Use typed storage, or validate integer tags and flags before constructing values. Reject invalid encodings. |

In particular, `ProviderHeader` contains two slices and `GhostFact.visibility`
is an enum. `FrameProfile` is another target with three trailing padding
bytes under `DirectGenerics.infer-layout`. Use explicit initialized storage
for those bytes if the representation must remain 16 bytes. `Node`, `Token`
and `UseNode` have only integer fields. Preserve their packed layouts.

Check the source direction in `ParallelProve.address`, `isolated`, `join`
and `parallel-prove`. They view storage containing descriptors or tagged
results as integers or bytes. Keep the worker ABI, separation checks,
stack lifetime and synchronization explicit. Coordinate typed worker
storage with the call boundary before removing compatibility code. Do not
add a general cast exception for compiler modules.

## Stage 5A ownership

Assign each tracked path once. A directory includes its descendants.
Compiler file names below omit `.blade`. A prefix matches a basename in
the named directory. `Rest` excludes all other rows for that directory.
T4 and T5 own only files immediately inside `test/runner`, partitioned by
bytewise filename order. F and W use the inventory definitions above.

| Shard | Paths | Tracked | Blade | F | W |
| --- | --- | ---: | ---: | ---: | ---: |
| C1 | `compiler/analysis`: `check direct_context direct_loans` | 3 | 3 | 290 | 79 |
| C2 | `compiler/analysis`: `direct_async direct_effects direct_providers direct_sources` | 4 | 4 | 225 | 138 |
| C3 | Rest of `compiler/analysis` | 6 | 6 | 256 | 107 |
| C4 | `compiler/driver` and `compiler/diagnostics` | 10 | 10 | 223 | 66 |
| C5 | `compiler/syntax` and `compiler/optimization` | 10 | 10 | 195 | 90 |
| C6 | `compiler/targets/direct.blade` only | 1 | 1 | 170 | 139 |
| C7 | `compiler/targets`: prefix `direct_` | 6 | 6 | 123 | 82 |
| C8 | Rest of `compiler/targets` | 4 | 4 | 264 | 142 |
| C9 | `compiler/verification`: prefix `direct_` | 5 | 5 | 409 | 221 |
| C10 | `compiler/verification`: `cache` and prefixes `ghost_ parallel_ proof_ prove_` | 9 | 9 | 381 | 154 |
| C11 | Rest of `compiler/verification` | 11 | 11 | 560 | 36 |
| S1 | `std/system`, `std/net` and `std/io` | 32 | 32 | 511 | 154 |
| S2 | `std/collections` and `std/encoding` | 35 | 35 | 493 | 95 |
| S3 | Rest of `std`, including `catalog` | 30 | 29 | 200 | 12 |
| E | `examples` | 80 | 59 | 211 | 50 |
| T1 | `test/blade`: `compiler proof prover` directories | 187 | 65 | 742 | 354 |
| T2 | `test/blade`: `ct stdlib` directories | 150 | 124 | 879 | 45 |
| T3 | Rest of `test/blade` | 161 | 69 | 516 | 195 |
| T4 | `test/runner` direct files before `m` | 71 | 33 | 847 | 900 |
| T5 | `test/runner` direct files from `m` onward | 48 | 24 | 489 | 435 |
| T6 | All subdirectories of `test/runner` | 154 | 47 | 528 | 394 |
| T7 | `test/mutation`, `test/property` and `test/reference` | 232 | 167 | 1058 | 177 |
| T8 | Rest of `test` | 322 | 179 | 497 | 106 |
| Total | 23 disjoint sets | 1571 | 932 | 10067 | 4171 |

1. Agree on interface deltas before editing callers. C1 owns the driver
   definition, C7 the workspace construction, C8 the output API and T5
   `process.blade`. Test their proposed interfaces against scratch copies
   of dependent files. Land each interface with all required callers as
   a working unit. No shard owns another shard's fixtures.
2. Convert closed module groups using the same imports and standard library
   as their callers. Keep trust, exported access, proof and resource
   obligations. T1 alone updates `test/blade/compiler/*.local` and
   `stage0.cases` from measured changes. T5 alone updates `project.groups`.
   Coordinate changes to string-built fixtures, generated code and expected
   source spans. Check reference windows in `std/system/io_uring.blade`,
   `std/system/parallel.blade` and the test corpus before removing their
   special handling in the seven compiler files that mention them.
3. Run the [migration grammar check](../test/reference/test_migrate_contracts.py),
   targeted dev and verified release tests, and `blade verify` on both
   binaries. Include the loan migration, alias lifetime and dynamic
   disjointness suites. Check both accepted and rejected examples. Run the
   exact Stage 1 command, cold fixed points, `./check.sh --full` and
   `./test.sh` before removing compatibility paths. The 23 sets do not cover
   `bootstrap`, `bench`, `grammar`, `tools` or documentation. Check those
   consumers separately before deleting the old grammar.

## Reproduce the projection

Run in a clean checkout of the snapshot. Only the scratch tree is converted.
The final check is expected to stop at `fresh-workspace` on that revision.

```sh
export LC_ALL=C
./bootstrap.sh build
scratch=$(mktemp -d)
cp -R compiler "$scratch/"
python3 tools/migrate_contracts.py --write "$scratch/compiler"
build/lisp0 bootstrap/compiler/boot.lisp compiler/*/*.blade -o "$scratch/base"
build/lisp0 bootstrap/compiler/boot.lisp "$scratch"/compiler/*/*.blade -o "$scratch/projected"
cmp "$scratch/base" "$scratch/projected"
build/blade check "$scratch"/compiler/*/*.blade
```

For example, to inspect just the `mir` row using the same copies:

```sh
file=compiler/optimization/mir.blade
set -- "$scratch/$file"
for path in compiler/*/*.blade
do
    if [ "$path" != "$file" ]; then set -- "$@" "$path"; fi
done
build/blade check "$@"
```
