# Choose a backend

Run these examples from the repository root after the [bootstrap](architecture.md).
Ordinary `build` produces a checked x86-64 Linux ELF. ARM64 and Wasm32
accept one input module and require explicit function bounds. They support
subsets of the language and do not run the x86-64 machine verifier.

## x86-64 Linux

Use the [word counter](architecture.md#follow-a-native-build) for an
end-to-end native build. To inspect code size, stack peaks and loops without
timing the program, run:

```sh
build/blade_rel inspect --why-slow App.app --std=LinuxHost examples/wc.blade
```

The [direct backend](../src/direct.blade) emits machine code and packages
it with a function directory for [verification](verification.md). Checked
builds can fall back from tuned code to wide code. Raw Release benchmarks
skip the final audit, so their image and timing need not match checked
Release. Instrumented `trace` builds are for diagnostics, not verification.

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

Expect `Blade:` on the first line and `HELLO, WORLD!` on the second.
This exercises the simulator's supported instructions. It does not measure
ARM64 hardware performance.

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

Expect `55`. This checks one input, not the
[general contract](verification.md#read-an-audit).

## Compare the same workload across compilers

Use a quiet machine. Replace CPU 5 with an allowed CPU in both commands.
The native comparisons use `taskset` and GCC. The C reference script also
needs `cc`, Clang and static libc.

```sh
CPU=5 bench/run_native.sh --checked --compare-c --workload mini_compile --trials 3
CPU=5 bench/ref_c/run.sh mini_compile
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
checksum. These are module call times, not native process or startup times.
