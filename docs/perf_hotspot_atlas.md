# Compiler size and performance atlas

Revision `62ffdc4549083523a74ac9259238c38ba6ee25f8573700e82cf45c7d42d79e2e`
uses 19 compiler modules (762,122 bytes, 23,773 lines). The standard library
is an audit input, not a self-build input. These results describe that
revision on one Linux x86-64 KVM guest, not performance thresholds.

**For faster self-builds, start with token scanning and relocation.**
`Lex.lex` including its callees accounted for 17.23% of Release CPU
samples. `Direct.shrink` accounted for another 7.70%. The largest native
gaps were in `sat_tiny` and `sexpr_parse`. Their samples concentrated in
propagation and recursive parsing, respectively. The dot product was
near parity in the longer run.

## Self-builds

[The scoreboard](../bench/scoreboard.sh) measured a cold bootstrap at
410 ms (10 ms clock resolution). Each self-build time below is the median
of 21 unprofiled, same-mode wall times including startup and output. Each
output matched its input executable byte for byte. There was no proof cache.

| Compiler | Wall ms | ELF bytes | Code bytes | Function bytes | Functions |
| --- | ---: | ---: | ---: | ---: | ---: |
| `build/blade1` (Dev) | 45.359312 | 331,436 | 322,212 | 322,106 | 568 |
| `build/blade_rel` (Release) | 43.034281 | 330,798 | 321,574 | 321,468 | 568 |

### CPU samples by phase

These are **samples, not elapsed phase times**. A separate run collected
user instruction pointers and call chains from 101 byte-checked self-builds
per mode. Each sample goes to the first matching stack frame in the order
shown, even if its instruction pointer was in a shared helper. The residual
includes setup, layout, linking and samples outside the selected frames.

| Phase frame | Dev samples | Dev share | Release samples | Release share |
| --- | ---: | ---: | ---: | ---: |
| `Lex.lex` | 14,807 | 17.15% | 14,892 | 17.23% |
| `Parse.parse` | 6,023 | 6.97% | 5,960 | 6.90% |
| `Direct.index-file` | 5,199 | 6.02% | 5,146 | 5.95% |
| `Direct.preflight` | 24,587 | 28.47% | 24,287 | 28.10% |
| `Direct.function` | 25,019 | 28.97% | 25,441 | 29.43% |
| `Direct.shrink` | 6,761 | 7.83% | 6,659 | 7.70% |
| `Direct.seal-core` | 256 | 0.30% | 256 | 0.30% |
| Other | 3,711 | 4.30% | 3,798 | 4.39% |
| Total | 86,363 | 100.00% | 86,439 | 100.00% |

The two largest phases are [Direct](../src/direct.blade) function emission
and proof preflight. They share work: 8,458 Release call chains contained
`Direct.discharge`, including calls from emission. Do **not** add those
samples to the phase totals. A faster proof path must still generate the
obligations and replay every certificate.

### Ten hottest named functions

Ranked by Release **self** samples. A recursive stack counts once, at the
sampled instruction. This view locates work rather than charging it to a
caller. Dev columns refer to the same functions, not a second ranking.

| Rank | Function | Dev samples | Release samples | Release share | Release bytes |
| ---: | --- | ---: | ---: | ---: | ---: |
| 1 | `Lex.lex` | 5,785 | 6,074 | 7.03% | 1,111 |
| 2 | `Parse.parse` | 5,528 | 5,463 | 6.32% | 1,227 |
| 3 | `Direct.shrink` | 5,458 | 5,378 | 6.22% | 2,005 |
| 4 | `Lex.scan-atom` | 5,133 | 5,089 | 5.89% | 404 |
| 5 | `Direct.intern` | 3,653 | 3,620 | 4.19% | 729 |
| 6 | `Direct.kind` | 2,895 | 2,911 | 3.37% | 33 |
| 7 | `Direct.word` | 2,477 | 2,444 | 2.83% | 120 |
| 8 | `X64.le` | 1,979 | 2,347 | 2.72% | 194 |
| 9 | `Lex.keyword` | 2,365 | 2,280 | 2.64% | 1,371 |
| 10 | `Direct.number` | 2,188 | 2,211 | 2.56% | 352 |

The ten rows account for 37,817 of 86,439 Release samples (43.75%). Two
**unnamed** checked-index helpers also matter. Release file offsets
`[153,175)` and `[175,198)` received 2,155 and 4,974 samples respectively.
Their 7,129 samples are not in the function ranking. The remaining sample
outside named functions was at offset 132.

Three experiments to prioritize:

1. In [Lex](../src/lex.blade), measure the cost of scanning an atom and
   reading it again for keyword classification. Try carrying a short token
   key through the scan while retaining exact byte comparison on matches.
   Check malformed inputs and the lex/parse parity tests, not only speed.
2. In `Direct.shrink`, compare the current per-byte relocation map and copy
   passes with processing runs of untagged bytes between relocation sites.
   Preserve the complete old-to-new target mapping. Check identical output
   on both fixed points, including short-branch boundaries and trap paths.
3. `Direct.kind`, `Direct.next` and `Direct.word` together accounted for
   7,559 Release self samples. Measure whether reusing a checked node within one
   basic block reduces repeated lookups. Invalidate reuse on writes, calls
   or a change of index. Preserve bounds checks and trap order.

## Largest compiler functions

[The Blade ELF profiler](../bench/elf_profile.blade) counts file bytes,
including inline data. Each image also has a 120-byte header, 106 code
bytes outside named functions and a 9,104-byte trailer. IDs are one-based
in source declaration order. The same 25 functions ranked in the same order
in both images. The offset is the Release file offset in decimal, not a
virtual address. Stack is the declared byte bound, not observed stack use.

| Rank | ID | Function | Dev bytes | Release bytes | Offset | Stack |
| ---: | ---: | --- | ---: | ---: | ---: | ---: |
| 1 | 213 | `Direct.apply` | 6553 | 6553 | 99095 | 258032 |
| 2 | 336 | `Direct.build-core` | 4896 | 4889 | 183198 | 376608 |
| 3 | 403 | `Main.main` | 4477 | 4464 | 224146 | 377488 |
| 4 | 480 | `TVal.ct-alu` | 3997 | 3986 | 277299 | 216 |
| 5 | 241 | `Direct.statement` | 3757 | 3749 | 125386 | 294848 |
| 6 | 46 | `Cache.sha256` | 3738 | 3736 | 22184 | 1104 |
| 7 | 472 | `TVal.frame-cfg` | 3334 | 3325 | 265949 | 640 |
| 8 | 84 | `Check.infer` | 3177 | 3164 | 43438 | 856 |
| 9 | 305 | `Direct.scan-block` | 3154 | 3145 | 159454 | 374560 |
| 10 | 326 | `Direct.inv-expr` | 3117 | 3116 | 170547 | 28560 |
| 11 | 469 | `TVal.ordinary` | 3029 | 3029 | 262003 | 232 |
| 12 | 477 | `TVal.ct-control` | 2833 | 2813 | 270562 | 360 |
| 13 | 531 | `Wasm32.w-expr` | 2730 | 2730 | 304914 | 58112 |
| 14 | 195 | `Direct.arith` | 2719 | 2712 | 84122 | 257504 |
| 15 | 479 | `TVal.ct-memory` | 2517 | 2508 | 274791 | 312 |
| 16 | 204 | `Direct.scan-span` | 2506 | 2498 | 92923 | 27672 |
| 17 | 400 | `Main.compile` | 2460 | 2459 | 220833 | 16608 |
| 18 | 242 | `Direct.prefix-set` | 2373 | 2370 | 129135 | 27400 |
| 19 | 484 | `TVal.ct-cfg` | 2300 | 2295 | 283105 | 656 |
| 20 | 489 | `Vcgen.rank-claims` | 2292 | 2287 | 290146 | 392 |
| 21 | 429 | `Parse.predict` | 2163 | 2163 | 239872 | 208 |
| 22 | 172 | `Direct.prove-loop` | 2085 | 2078 | 71809 | 2016 |
| 23 | 285 | `Direct.span-value` | 2015 | 2015 | 150088 | 3432 |
| 24 | 334 | `Direct.shrink` | 2006 | 2005 | 180039 | 368 |
| 25 | 331 | `Direct.inv-function` | 1999 | 1995 | 176473 | 29216 |

These rows total 76,227 Dev and 76,084 Release bytes. They account for
23.67% of Release function bytes but only 10.76% of Release self samples.
For example, `Direct.apply` is the largest function but took just 173 self
samples. Its callees explain most of its 8,118 inclusive samples. For size,
measure common instruction and call encodings across [Direct](../src/direct.blade)
(148,743 function bytes) and [TVal](../src/tval.blade) (39,349), rather
than removing rarely executed checks or specializing individual programs.

## Native workload gaps

[The native runner](../bench/run_native.sh) checked all eight checksums.
Each row uses three trials per implementation, one warmup and five timed
kernels per trial. The table reports the median of the three trial medians.
A positive difference means Blade took longer. The ratio is GCC time
divided by Blade time. The final column gives the ratio from a separate
one-trial run.

| Workload | ELF bytes | Blade ms | GCC -O3 ms | Difference ms | Ratio | One trial |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| `quicksort` | 6395 | 36.995262 | 69.792775 | -32.797513 | 1.887x | 1.869x |
| `sha256` | 8659 | 54.884008 | 268.111124 | -213.227116 | 4.885x | 4.924x |
| `byte_scan` | 6729 | 8.959549 | 17.698520 | -8.738971 | 1.975x | 1.950x |
| `sexpr_parse` | 6960 | 24.729750 | 16.479955 | +8.249795 | 0.666x | 0.695x |
| `btree_ops` | 10537 | 169.723871 | 184.111128 | -14.387257 | 1.085x | 1.086x |
| `simd_dot` | 6716 | 50.174946 | 50.057139 | +0.117807 | 0.998x | 0.922x |
| `sat_tiny` | 8588 | 56.618538 | 34.402928 | +22.215610 | 0.608x | 0.606x |
| `mini_compile` | 6971 | 0.675862 | 0.681527 | -0.005665 | 1.008x | 1.003x |

The three slower rows need different follow-ups. For each workload, a
separate profile sampled three executions of the native driver. Counts
below retain only stacks containing the kernel entry point. They exclude
input generation and checksum work, include warmups, and are not the
timings above. Offsets refer to the corresponding workload ELF.

- [`sat_tiny`](../bench/blade/sat_tiny.blade) needs a **39.24%** cut in
  Blade time to tie GCC in this run. Of 10,826 samples under `SatTiny.solve`,
  7,263 landed in `propagate`, 1,774 in `search` and 1,252 in `assign`.
  Offsets `0x2b5` and `0x2d5`, just after two checked indexed loads, received
  1,033 and 544 samples. Test keeping independent base/index pairs in
  registers through both loads. Check signed arithmetic, array guards and
  returned models. Samples near loads do not by themselves establish stalls.
- [`sexpr_parse`](../bench/blade/sexpr_parse.blade) needs **33.36%**.
  Of 4,499 samples under `SExprParse.read_all`, 4,305 were in the recursive
  `parse`. At `0x1d5` the code starts another address calculation for a
  neighboring field. At `0x306` it spills a pointer and immediately reloads
  it. Try base-plus-displacement stores and local spill elimination where
  address identity, aliasing and lifetime allow. Compare the full node output.
- [`simd_dot`](../bench/blade/simd_dot.blade) needs **0.23%** in the
  three-trial comparison. The single-trial gap was 4.228691 ms, versus
  0.117807 ms over three trials. Do not infer a stable deficit. Of 1,290
  `SimdDot.dot` samples, 1,243 fell in `[0x3d5,0x425)`, the vector loads and
  multiplies. Each kernel streams two 400 MB inputs. Repeat with controlled
  memory traffic before changing code generation. Keep the 32-lane order
  and exact floating-point checksum.

## Canonical WASM32 workloads

[The V8 harness](../test/wasm32_native/canonical.mjs) reproduced each
module byte for byte with stage 0, Dev and Release. All eight outputs and
checksums passed. Clang `-Oz` is the **size** baseline. Only Blade's
`run` was timed, with five samples. These full modules are smaller than
the Clang modules in all eight cases, by 2,248 bytes in total (33.91%).

| Workload | Blade bytes | Clang -Oz bytes | Bytes saved | Blade V8 median ms |
| --- | ---: | ---: | ---: | ---: |
| `quicksort` | 279 | 486 | 207 | 88.220 |
| `sha256` | 953 | 1144 | 191 | 278.818 |
| `byte_scan` | 173 | 212 | 39 | 214.267 |
| `sexpr_parse` | 432 | 771 | 339 | 14.593 |
| `btree_ops` | 1217 | 2027 | 810 | 206.118 |
| `simd_dot` | 188 | 250 | 62 | 27.456 |
| `sat_tiny` | 705 | 982 | 277 | 37.086 |
| `mini_compile` | 434 | 757 | 323 | 0.298 |
| Total | 4381 | 6629 | 2248 | — |

## Source audit

`audit --status` covered 19 compiler and 13 standard-library modules in
one invocation. Of 1,017 explicit logical clauses, 31 had replay evidence
and 986 did not. Of those 986, 432 were exported obligations. This is
[preflight status](architecture.md#contract-proof-status), not a measure
of execution coverage or a claim that unproved predicates are false.

| Clause | Proved | Unproved |
| --- | ---: | ---: |
| `requires` | 14 | 361 |
| `ensures` | 1 | 338 |
| Loop `invariant` | 16 | 285 |
| Struct `inv` | 0 | 2 |

The audit reports 1,335 explicit resource bounds separately. It does not
run `--invariants`, `--nonfunc` or the machine-code audit. The independent
[contract suite](../test/blade/check_contracts.sh) checked all 568 exact
stage-0 stack bounds, with 377,488 bytes for `Main.main`.

## Reproduction

Host: Intel Xeon at 2.90 GHz, guest CPU 14, GCC 15.2.0, Clang 21.1.8,
Node 26.10.0. Use an allowed CPU on the comparison host. Run from the
repository root at the revision above. Timings can vary on a shared host.

```sh
export LC_ALL=C
./bootstrap.sh build
./bench/profile_size.sh
./bench/profile_size.sh build/blade1 --all
./bench/profile_size.sh build/blade_rel --all
build/blade_rel audit --status src/*.blade src/std/*.blade
taskset -c 14 ./bench/scoreboard.sh --samples 21
taskset -c 14 ./bench/run_native.sh --trials 1 --compare-c
taskset -c 14 ./bench/run_native.sh --trials 3 --compare-c
taskset -c 14 make -C test/wasm32_native bench
```

[`profile_size.sh`](../bench/profile_size.sh) rebuilds and compares both
compilers before labeling their top 20 functions. To label all rows,
join each `--all` ID to the corresponding `(fn` declaration in `src/*.blade`
order, keeping the module name. The ELF directory does not store names.

To inspect a native kernel, use the exact module order from the runner.
For example, `SatTiny.propagate` is function 2 in this image:

```sh
w=sat_tiny
build/blade_rel --mode=release "bench/blade/$w.blade" \
    "bench/blade/native/$w.blade" bench/blade/lib/*.blade -o "build/$w"
./bench/profile_size.sh "build/$w" --all
objdump -D -b binary -m i386:x86-64 -M intel \
    --start-address=348 --stop-address=915 "build/$w"
```

For CPU attribution, use Linux `perf_event_open` with `PERF_COUNT_SW_TASK_CLOCK`,
user IPs and user frame-pointer call chains, enabled on exec. The period
was 50,000 ns per compiler sample, 100,000 ns for parsing and SAT, and
1,000,000 ns for the dot product. Profile `build/blade1 --mode=dev` and
`build/blade_rel --mode=release` with `src/*.blade -o OUTPUT`, comparing
each result to the running compiler. No compiler instrumentation is needed.
Subtract `0x400000` from the sampled IP and look up the half-open interval
`[start, start + size)` in the matching ELF report. For older frames use
the return address minus one before lookup. A sampled IP can trail the
instruction responsible for the cost. Use these counts to choose experiments,
not to predict exact speedups.
