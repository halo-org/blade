# From seed bytes to a checked executable

Start in the repository root on x86-64 Linux. Use a trusted checkout on a
filesystem that allows execution. The bootstrap needs a POSIX shell, `mkdir`
and `chmod`. It does not need an installed Blade compiler, C compiler or linker.

```sh
./bootstrap.sh build
build/blade_rel --help
```

## Two fixed points

[bootstrap.sh](../bootstrap.sh) uses each tool to build the next.
All output names below are relative to `build/`.

1. The shell decodes [hex0.hex](../seed/hex0.hex) into `hex0`.
2. `hex0` decodes [asm0.hex](../seed/asm0.hex) into the assembler `asm0`.
3. `asm0` assembles [lisp0.asm](../lisp/lisp0.asm) into the interpreter `lisp0`.
4. `lisp0` runs [boot.lisp](../boot/boot.lisp) on `src/*.blade` to produce
   `blade0`. This pass erases proofs and does not enforce purity.
5. `blade0` compiles the same sources in Dev and Release modes. The resulting
   compilers rebuild themselves. The Dev compiler also builds Release.

| Mode | Built by `blade0` | Self-rebuild | Release built by `blade1` |
| --- | --- | --- | --- |
| Dev | `blade1` | `blade2` | |
| Release | `blade_rel0` | `blade_rel2` | `blade_rel` |

[fixed.lisp](../boot/fixed.lisp) requires byte equality **within each row**.
Dev and Release need not match each other. The script also runs the native
verifier in `blade1` and `blade_rel0` on their own images.

A fixed point establishes reproducibility, not compiler correctness. The
script already executes the tools it checks. A consistent error can survive
every rebuild. The trusted computing base for this bootstrap includes the
seed chain, sources, build environment and machine. The independent C
[checkers](verification.md#independent-c-checker) are test tools, not build
dependencies.

## Follow a native build

```sh
build/blade_rel check --std=LinuxHost examples/wc.blade
build/blade_rel build --nonfunc --std=LinuxHost examples/wc.blade -o build/count
build/blade_rel verify build/count
printf 'one two\n' | build/count
```

Expect `1 2 8` for lines, words and bytes. The [word counter](../examples/wc.blade)
exports `App.app`, not `main`. The [Linux host](../src/std/entry/host_linux.blade)
supplies the exported no-argument `main` returning `u64` and handles console
operations. Use `check` for syntax and purity. It does not produce an image.

[Main](../src/main.blade) dispatches an ordinary native `build` to
`build-core` in [Direct](../src/direct.blade).

- Load one module per input file. With `--std` the
  [loader](../src/direct_providers.blade) fills missing imports from the
  [standard library catalog](../src/std/catalog).
- Bind declarations, check imports and exports and specialize calls for the
  selected [effect handlers](../src/direct_effects.blade).
- Select a code generation profile. Check the entry point, types and layouts.
  Apply [proof rules](../src/direct_proof.blade) while compiling the bodies
  and emit an x86-64 ELF image in memory. `--nonfunc` adds
  [resource and invariant checks](sans-io.md#check-the-storage-and-work-budgets).
- Audit the image before writing it. If the tuned image fails, the compiler
  tries the wide encoding. That image must pass the same audit. `verify`
  repeats the machine checks from the file without loading the source.

The internal bootstrap modes are not the public checked build. The
[single-module certificate pipeline](verification.md#replay-a-proof) and
[ARM64 and Wasm32 targets](backends.md) are also separate paths. Choose
[verification checks](verification.md) according to the claim you need.
