# Blade

Blade is a systems language with a self-hosting compiler for x86-64 Linux.
It writes standalone ELF executables. A native `build` checks the generated
machine code before writing it. That check does not prove every source
contract. See [Compiler architecture](docs/architecture.md) for the limits
of each compiler interface and the ARM64 and WebAssembly subsets.

## Build from source

Run these commands from the repository root on x86-64 Linux. Use a writable
filesystem that permits execution. The bootstrap runs code from the checkout.
It needs POSIX `/bin/sh`, `mkdir`, `chmod` and `cmp`. It does not need a C
compiler, assembler, linker, Python or a previous Blade installation.

```sh
./bootstrap.sh build
./check.sh --built build
```

Seed bytes: hex0 257 + asm0 1,318 = 1,575. Lisp0: 7,999 bytes.

The seeds build the Lisp0 interpreter. It runs the boot compiler on
`src/*.blade`. The resulting compiler rebuilds itself. The script verifies
the Dev and Release images and checks each fixed point byte for byte.
The commands here use `build/blade_rel`. Without a directory argument,
the bootstrap writes to `build/bootstrap/`.

## Compile a program

```sh
cat >build/demo.blade <<'BLADE'
(module Demo
  (export main)
  (import)

  (fn main (params) u64
    (bounds (stack 64) (steps 64))
    (spec
      (ensures (== result 9)))

    (body
      (return 9))))
BLADE
./check.sh --built build build/demo.blade
build/blade_rel build build/demo.blade -o build/demo
build/blade_rel verify build/demo
status=0
build/demo || status=$?
printf '%s\n' "$status"
```

The program returns 9 as its exit status. For a multi-module program, pass
all imported modules before `-o`. Use `build/blade_rel fmt FILE` to print
canonical S1 without modifying the input. The [S1 guide](docs/architecture.md#compact-s1)
explains the default clauses omitted from this example.

## Check, test and measure

In addition to the bootstrap tools, these commands use `rm`, `mktemp`,
`cp`, `cat`, `dd`, `grep`, `ln` and `wc`. They do not need a C compiler or
Python. The workloads need about 800 MB of memory. The drivers use Linux
`/proc` and pin benchmarks to the first allowed CPU when `taskset` permits.

```sh
./check.sh
./test.sh --full
./bench/run_native.sh --trials 1
./bench/scoreboard.sh --samples 3 --json
```

- `check.sh` builds in a temporary directory by default. It checks syntax,
  formatting and the public contract and trust view. With no source paths,
  it also checks the documented executable sizes. It reports proved and
  unproved clauses. Use [`audit --status`](docs/architecture.md#contract-proof-status)
  to inspect each clause. An accepted contract need not be proved.
- `test.sh` rebuilds in `build/` and includes all eight workload checksums.
  `--full` adds compiler contract, grammar, replay, seed, kernel, constant-time,
  ARM64 and WebAssembly checks. Neither mode boots the Multiboot2 guest.
- `run_native.sh` uses `build/blade_rel`. Each trial checks the workload
  checksum and times five runs after a warmup. Add `--compare-c` to compare
  with the independent GCC `-O3` baseline.
- `scoreboard.sh` starts from the seeds in a private directory. It compares
  every timed self-compile with the corresponding compiler. Add `--cache`
  to measure a warm Release rebuild on a private source copy. Each timed
  rebuild must hit every module in the cache. Add `--native` to include the
  eight workloads.

Optional host tests use external tools. Run `python3 test/run_all.py --quick --json`
for the host suite or `make -C test/wasm32_native bench` for the WebAssembly
size and checksum comparison. See [Independent tests](docs/architecture.md#independent-tests)
for their dependencies.
