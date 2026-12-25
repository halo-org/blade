# Blade

Blade is a systems language with a self-hosting compiler for x86-64 Linux.
The compiler writes standalone ELF executables. It checks some operations,
such as indexing, but does not prove every specification or resource bound.

## Build from source

From the repository root, run `./bootstrap.sh`. You need `/bin/bash`, `mkdir`,
`chmod`, `cmp` and a writable directory that allows execution. The script builds
and runs code from the checkout. It compares successive compiler binaries
byte for byte in both development and release modes. The release compiler is
`build/bootstrap/blade_rel`.

## Run the native tests

Run `./test.sh` for a cold build in `build/` followed by the CLI, seed,
Lisp0, boot compiler, native compiler, x86-64, guest image and library
tests. The runner verifies all eight full workload checksums once. It
checks the Multiboot2 image without booting a guest. The summary counts
reported checks and controls, not timing repetitions. Times come from
`/proc/uptime` at 10 ms resolution.

Run `./test.sh --full` to add compiler contracts, Release intrinsics and
loops, proof cache replay, ELF audits, grammar tables, deterministic
simulation, seed simulation, kernel self-checks and ARM64 encoding checks.
Neither mode needs Python, Make or a C compiler.

To test the full suite with a minimal `PATH`, use the following setup.
The bootstrap and some suites also invoke `/bin/bash` by absolute path.

```sh
(
  set -eu
  tools=$(mktemp -d)
  trap 'rm -rf "$tools"' EXIT
  for name in sh mkdir rm chmod cmp mktemp grep wc cp cat ln dd; do
    ln -s "$(command -v "$name")" "$tools/$name"
  done
  env -i PATH="$tools" ./test.sh --full
)
```

## Compile a program

```sh
cat >build/demo.blade <<'EOF'
(module Demo (export main) (import)
  (fn main (params) u64
    (uses)
    (bounds (stack 64) (heap 0) (steps 64))
    (body (return (+ 3 6)))))
EOF
./build/bootstrap/blade_rel --mode=release build/demo.blade -o build/demo
status=0
./build/demo || status=$?
printf '%s\n' "$status"
```

The program returns 9 as its exit status. Pass additional module files before
`-o` to resolve imports. See [Architecture](docs/architecture.md) for the two
compiler interfaces, their verification limits and the test dependencies.

## Run the host tests

```sh
python3 test/run_all.py --quick --json
```

This separate test runner needs Python 3, Make, GCC, Clang, binutils and
sanitizer runtimes. It exits nonzero if a suite fails. The JSON report lists
the suites it ran. Run `make -C test/wasm32_native bench` separately to compare
WebAssembly sizes and checksums with Node.js, Clang and a WebAssembly linker.
