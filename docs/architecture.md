# Compiler architecture

## Bootstrap

[bootstrap.sh](../bootstrap.sh) decodes `seed/hex0.hex` with Bash. The resulting
`hex0` decodes `seed/asm0.hex`. The `asm0` assembler builds `lisp/lisp0.asm` into
`lisp0`, which runs `boot/boot.lisp` on `src/*.blade` to produce `blade0`.
The Lisp compiler erases proof annotations. It does not verify them.

Each subsequent build compiles the same source files. The library modules in
`src/std/` are separate inputs, not part of this glob.

| Mode | Compiler chain | Required byte equality |
| --- | --- | --- |
| Dev | `blade0` builds `blade1` which builds `blade2` | `blade1` and `blade2` |
| Release | `blade0` builds `blade_rel0` which builds `blade_rel2`. `blade1` builds `blade_rel`. | All three Release images |

The Dev and Release chains run in parallel. The extra Release build checks
that both `blade0` and `blade1` produce the same compiler. While three compiler
processes rebuild the images, the driver runs each first image's `verify`
command on itself. Both checks and all byte comparisons must pass.

These comparisons establish fixed points for these inputs. A compiler that
reproduces a bug can also reach a fixed point.

## Compilation and verification

[Main](../src/main.blade) selects the compilation path by command syntax, not
by optimization mode or file count. Both paths tokenize and parse source.
The [S1 grammar](../grammar/blade.ebnf) and [Core grammar](../grammar/blade_core.ebnf)
describe syntax. Neither guarantees that a program can be compiled.

Declare all axioms together immediately after the module's import list.
A later axiom is a syntax error, even after a metadata declaration.
Run `build/bootstrap/blade_rel fmt FILE` to print canonical source. It leaves
one blank line before each declaration and before each function body,
with no blank lines inside the body.

### `--mode=dev|release MODULE... -o OUTPUT`

This form selects [Direct](../src/direct.blade) even with a single input.
The bootstrap uses this interface to rebuild the compiler.
Supply all imported modules and one exported `main` with no parameters and a
`u64` result. Direct resolves names, checks layouts and types, and emits x86-64
code with a stack calling convention. It patches calls and writes an ELF file.

Direct generates verification conditions for field extents, the internal
frame limit, selected literal arithmetic and guarded indexing. For an index
it checks the emitted comparison and trap branch before assuming the index is
in range. A failed guard exits the program with status 255. This is not a
proof that the guard will succeed. Direct does not verify arbitrary function
contracts or replay a translation certificate for the whole program.

### `dev|release INPUT OUTPUT MANIFEST`

This interface accepts a single module with unsigned integers, booleans and
slices. It limits input to 1 MiB, 64 functions and 256 intermediate instructions
per function. The entry point `main` can take one `u64` argument, the number of
command-line arguments excluding the program name, or no arguments.

[Check](../src/check.blade) checks types and effects. [Mir](../src/mir.blade)
lowers functions to numbered instructions. [Vcgen](../src/vcgen.blade) generates
conditions from these instructions, including arithmetic, indexing and
supported assertions, postconditions and loop annotations.

The backend optimizes, encodes and links the program. [TVal](../src/tval.blade)
builds and replays a translation certificate before Main writes either file.
The `BTV1` manifest contains the exact ELF image and maps instruction locations.
Replay also needs the intermediate instructions and code generation plans.
To use this interface on the [example](../README.md#compile-a-program), run:

```sh
./build/bootstrap/blade_rel release build/demo.blade build/checked build/demo.btv
```

### Shared proof checks

In both modes, each generated condition needs a certificate from
[Solver](../src/solver.blade) that [Kernel](../src/kernel.blade) accepts.
Unknown results and failed replay stop compilation. These checks depend on
the compiler generating the right conditions. They do not establish general
memory safety, termination, constant-time execution or all declared bounds.

## Independent tests

[The native runner](../test.sh) builds the compiler from the seeds. Its
`--full` suites test the compiler itself, including Release code generation,
proof cache invalidation and ELF checks. Run `sh test/native_elf_audit.sh build`
to audit the compiler just built by `test.sh`. Without an argument the
audit builds a fresh compiler.

C and Python are not bootstrap inputs. The optional
[host runner](../test/run_all.py) reports which suites it ran. Independent
checks include the [x86-64 model](../test/isa_x86_64/), the
[ELF auditor](../test/elf_audit/) and [kernel tests](../test/proof_kernel/)
with sanitizers and x86-64 hardware comparisons. The [C simulator](../test/dst/)
also exercises cache, dependency and trust failures outside the native
write-ahead log replay tests.

Use `sh bench/scoreboard.sh` to measure self-compilation. Use
`sh bench/run_native.sh --trials 1` to time all eight native workloads.
Add `--compare-c` for the independent [C baseline](../bench/ref_c/).
