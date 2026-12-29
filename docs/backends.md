# Choose a backend

Run these examples from the repository root after the [bootstrap](architecture.md).
Choose the output by its consumer. Only the default native build runs
Blade's x86-64 machine verifier. Both cross-targets support subsets of the
language, accept a single module and require explicit function bounds.

| Build | Output | How to exercise it here |
| --- | --- | --- |
| `build` | x86-64 Linux ELF | Run it directly and repeat the machine checks with `verify`. |
| `build --target=arm64` | ARM64 ELF | Translate the guest program with the repository simulator. |
| `build --target=wasm32` | WebAssembly module | Instantiate it in Node.js and call an export. |

## x86-64 Linux

Use the [word counter](architecture.md#follow-a-native-build) for an
end-to-end native build. To inspect code size, stack peaks and loops without
timing the program, run:

```sh
build/blade_rel inspect --why-slow App.app --std=LinuxHost examples/wc.blade
```

Read `profile` to identify the selected encoding. `frame-bytes` describes
local storage, not the total stack requirement. The peak for `App.app`
includes the call path through `App.count-input`.

The [direct backend](../src/direct.blade) packages the code with a function
directory for [verification](verification.md#audit-a-native-image). A
checked build can fall back from tuned to wide code. Raw Release benchmarks
skip the final audit. Instrumented `trace` builds are for diagnostics.

For an independent check of instruction encodings, use an AVX2-capable
host with GNU Make, GCC, Clang and sanitizer runtimes:

```sh
make -C test/isa_x86_64 test
```

The [differential test](../test/isa_x86_64/diff.c) generates bounded
sequences and compares the [C model](../test/isa_x86_64/model/x86.c)
with the processor. Look for `diff_mismatches=0` under GCC, Clang and
sanitizers. This tests the modeled instructions, not arbitrary ELF files.

## ARM64 Linux

The [ARM64 backend](../src/arm64.blade) supports explicit
[instructions](../test/arm64/hello.blade) as well as functions. This
[filter](../test/arm64/filter.blade) uses `arm64-linux` to wrap `run`
with a Linux entry point. On the x86-64 host, use the repository's
[simulator](../test/arm64/sim.blade) to translate the guest ELF to a host
executable:

```sh
build/blade_rel build --target=arm64 test/arm64/filter.blade -o build/filter.arm64
build/blade_rel build test/arm64/sim.blade -o build/arm-sim
build/arm-sim build/filter.arm64 build/filter-host --linux >/dev/null
printf 'Hello, World!\n' | build/filter-host
```

The filter reads a seven-byte prefix from linear memory and converts
ASCII lowercase letters in the input. Expect `Blade:` on the first line
and `HELLO, WORLD!` on the second. `--linux` selects the simulator's
process interface. The final command runs `filter-host`, not the guest
ELF. Its execution time does not measure ARM64 hardware performance.

## Wasm32

The [Wasm32 backend](../src/wasm32.blade) emits a module for a host to
instantiate. This [example](../test/wasm32_native/fib.blade) needs no imports.
Call its export from Node.js within the stated precondition `n <= 24`:

```sh
build/blade_rel build --target=wasm32 test/wasm32_native/fib.blade -o build/fib.wasm
node -e 'const code = require("fs").readFileSync("build/fib.wasm")
const mod = new WebAssembly.Module(code)
console.log(new WebAssembly.Instance(mod).exports.fib(10))'
```

Expect `55`. The host supplies the argument. Successful instantiation does
not establish the [source contract](verification.md#read-an-audit), and
this call checks only one input.

## Compare the same workload across compilers

Use a quiet machine. Select the first CPU the shell is allowed to use
so both runs measure the same processor. The native comparisons need
`taskset` and GCC. The C reference script also needs `cc`, Clang and
static libc.

```sh
cpu=$(awk '/^Cpus_allowed_list:/ {split($2, ids, /[,-]/); print ids[1]}' /proc/self/status)
CPU="$cpu" bench/run_native.sh --checked --compare-c --workload mini_compile --trials 3
CPU="$cpu" bench/ref_c/run.sh mini_compile
```

- [run_native.sh](../bench/run_native.sh) compares checked Blade with GCC
  `-O3`. Each trial has a warmup and five timed samples. The report takes
  the median of trial medians. Speedup is GCC time divided by Blade time.
- [ref_c/run.sh](../bench/ref_c/run.sh) runs C only. It adds GCC
  `-O3 -march=native` and Clang `-O3`. Its executable sizes include the
  harness and static libc. Its runtime excludes setup and checksums.

For a cold bootstrap and all eight [native workloads](../bench/blade/checksums.txt),
allow 800 MB for the dot product input. The [paired run](../bench/scoreboard.help)
rotates raw Release, checked Release and GCC on one CPU. Read `native_build`
for checked results and look for refused builds before comparing times.

```sh
bench/scoreboard.sh --paired --samples 3
```

For Wasm32, use Node.js and Clang with either `wasm-ld` or the linker
bundled with Rust:

```sh
make -C test/wasm32_native compare CASES=mini_compile
```

The [V8 harness](../test/wasm32_native/canonical.mjs) compares module sizes
and warmed execution with [Clang builds](../test/wasm32_native/clang.mjs)
at `-Oz` and `-O3`. It checks return values, output bytes and the workload
checksum. For `mini_compile`, look for `c8e78958eef6414b` in both the
native and V8 reports. Compare timings within one harness. A warmed
module call does not measure process startup.
