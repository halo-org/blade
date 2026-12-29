# From seed bytes to a checked executable

Start in the repository root on x86-64 Linux. Use a trusted checkout on a
filesystem that allows execution. The bootstrap needs a POSIX shell, `mkdir`
and `chmod`. It does not need an installed Blade compiler, C compiler or linker.

```sh
./bootstrap.sh build
build/blade_rel --help
```

## Two fixed points

[bootstrap.sh](../bootstrap.sh) uses each tool to build the next. The paths
below are relative to `build/`. Without the `build` argument the script
writes to `build/bootstrap/` instead.

1. The shell decodes [hex0.hex](../seed/hex0.hex) into `hex0`.
2. `hex0` decodes [asm0.hex](../seed/asm0.hex) into the assembler `asm0`.
3. `asm0` assembles [lisp0.asm](../lisp/lisp0.asm) into the interpreter `lisp0`.
4. `lisp0` runs [boot.lisp](../boot/boot.lisp) on `src/*.blade` to produce
   `blade0`. This pass erases proofs and does not enforce purity.
5. `blade0` compiles the same sources in Dev and Release modes. The resulting
   compilers rebuild themselves. The Dev compiler also builds Release.

| Mode | Built by `blade0` | Self-rebuild | Built by `blade1` in Release mode |
| --- | --- | --- | --- |
| Dev | `blade1` | `blade2` | |
| Release | `blade_rel0` | `blade_rel2` | `blade_rel` |

[fixed.lisp](../boot/fixed.lisp) requires byte equality **within each row**.
Dev and Release need not match each other. The script also runs the native
verifier in `blade1` and `blade_rel0` on their own images.

These comparisons check reproducibility. They cannot detect an error that
survives every rebuild. The script has already executed the tools it checks.
See the [trust model](trust-model.md) for the assumptions behind the build
and the independent checks you can run afterwards.

## Follow a native build

```sh
build/blade_rel check --std=LinuxHost examples/wc.blade
build/blade_rel inspect --effects App.app --std=LinuxHost examples/wc.blade
build/blade_rel build --nonfunc --std=LinuxHost examples/wc.blade -o build/count
build/blade_rel verify build/count
printf 'one two\n' | build/count
```

The [word counter](../examples/wc.blade) exports `App.app`, not `main`.
`check` checks syntax and purity without producing an image. Look for
`(uses Console)` in the `effects` report for `App.app` and `App.count-input`.
The [Linux host](../src/std/entry/host_linux.blade) supplies a no-argument
`main` returning `u64` and handles those console operations. `verify` exits
silently on success. The program prints `1 2 8` for lines, words and bytes.

To follow the source, start at `app`. An explicit `(return 0)` exits early
on success. The final expression `1` supplies the other result. In
`count-input`, `(let (mut counts) (type Counts))` creates zeroed storage.
`(mut-ref counts)` lets `count` update the same record across reads.
The [grammar](../grammar/blade.ebnf) describes the forms. The
[loan examples](../README.md#borrow-storage) explain the access rules.

[Main](../src/main.blade) sends an ordinary native `build` to `build-core`
in [Direct](../src/direct.blade). The compiler takes these steps:

1. Loads one module per input file. With `--std` the
   [loader](../src/direct_providers.blade) fills missing imports from the
   [standard library catalog](../src/std/catalog).
2. Binds declarations, checks imports and exports and specializes calls
   for the selected [effect handlers](../src/direct_effects.blade).
3. Checks the entry point, types and layouts. It applies
   [proof rules](../src/direct_proof.blade) while compiling function bodies
   and emits an x86-64 ELF image in memory. `--nonfunc` adds
   [resource and invariant checks](sans-io.md#check-the-storage-and-work-budgets).
4. Audits the image before writing it. If the tuned image fails the audit,
   the compiler tries the wide encoding. That image must pass the same
   audit. `verify` repeats the machine checks without loading the source.

The internal bootstrap modes are not the public checked build. The
[single-module certificate pipeline](verification.md#replay-a-proof) and
[ARM64 and Wasm32 targets](backends.md) are separate paths.
