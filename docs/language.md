# Blade source language

[Core](../grammar/blade_core.ebnf) is [S1](../grammar/blade.ebnf) without
vector types. This guide uses Direct, the [native compiler](architecture.md).

## A complete program

After [bootstrap](../README.md#build-and-run), save this as `build/demo.blade`:

```blade
(module Demo
  (export main)
  (import)

  (fn main (params) u64
    (bounds (stack 64) (steps 64))
    (spec
      (ensures (== result 9)))

    (body
      (return 9))))
```

```sh
build/blade_rel audit --strict build/demo.blade
build/blade_rel build --nonfunc build/demo.blade -o build/demo
status=0
build/demo || status=$?
printf '%s\n' "$status"
```

Expect `9`. The audit proves the return value. The build checks
[resource bounds](architecture.md#resource-checks) separately.

## Modules and functions

Write one ASCII module per file. Always list exports and imported modules.
Place `axiom` assumptions directly after `import` and before any `meta`.
Pass every provider explicitly. Native executables need one exported
`main` taking no arguments and returning `u64`.

Put `(pure)` immediately before `export` for [Sans-I/O](architecture.md#sans-io).
Pure functions may update caller storage but cannot perform I/O or allocate
heap memory. The check follows calls into unmarked modules.

Operators come first: `(+ x 1)`. Integers use decimal without leading
zeros or hexadecimal with `0x`. Byte strings support `\n`, `\"` and `\\`.
Use `meta` for notes. There are no comments.

Write function clauses in order:

1. `fn`, name, optional [generics](#generics), typed `params` and result
   type (`unit` for no value).
2. Optional metadata like `(meta ct true)` for the
   [constant-time policy](architecture.md#native-image-audit).
3. `uses` lists `(read s)`, `(write out)`, `linux`, `(trust name)` or
   effects. Omission declares no capabilities.
4. `bounds` requires `stack` and `steps`. Optional `heap` defaults to zero.
5. `spec` gives caller obligations (`requires`, default true) and promises
   (`ensures`). Use `result` and input state `(old x)`. Audit requires specs
   on exported functions.
6. Optional `proof` hints precede `body`. Hints alone prove nothing.

## Effects and handlers

An effect names operations, not their implementation. Import or export it
as a unit. These fragments come from [Proof](../test/blade/effects_contract.blade):

```blade
(effect Step
  (op advance (params (x u32)) u32
    (spec
      (requires (<= x 10))
      (ensures (<= result 11)))))
```

`task` declares `(uses Step)` and calls `(Step.advance v)`. List every
unhandled effect, even in callees or dead branches. An operation lists
each aggregate parameter once under `read` or `write` in `uses` before `spec`.

```blade
(handle (task 10)
  (with Step
    (op advance (params (x u32)) u32
      (body
        (return (+ x 1))))))
```

This stateless handler yields 11. Implement each operation once. Match names,
parameter order, types and result. Methods inherit access declarations.
The nearest handler covers the subject and its calls. Methods see only
outer groups and can [forward](../test/blade/effects_wire.blade) to them.
Entry points and functions exported by pure modules must close all effects.
See [portable effects](architecture.md#portable-effects) for freestanding targets.

- `return` resumes the operation's caller. For a contracted operation,
  callers must prove `requires` and methods must prove `ensures` on every
  normal return, including implicit zero. Compare unsigned parameters or
  [slice lengths](../test/blade/effects_lengths.blade) with literals in
  preconditions. Postconditions can also mention `result`. Handler state
  and opaque predicates cannot appear in operation contracts.
- `(escape value)` finishes the method's enclosing `handle` instead.
  Match the **subject's** result type, not the operation's. Use integers,
  booleans or `unit`. Pending computations are skipped, writes persist
  and operation postconditions do not apply. [Forwarding](../test/blade/effects_nested.blade)
  can exit an outer handler. Constant-time code cannot escape.
- `(with Stop (state s) ...)` lends methods exclusive access to a local
  struct or writable record reference until either exit. Neither the
  subject nor its arguments may alias `s`. Methods cannot capture other
  locals, rebind `s` or retain it. Return a primitive or `unit`. In
  [Early](../test/blade/effects_abort.blade), `(escape 40)` skips the rest
  of the subject but preserves the counter update and outer addition.
  The caller gets 50. See [how Direct lowers handlers](architecture.md#effect-specialization).

### Choosing a host

The pure [Host](../src/std/host.blade) module declares `Console`, `File`, `Args`, `Clock` and
`Log` without granting system access. [FizzBuzz](../examples/fizzbuzz.blade)
exports `App.app` with `(uses Console)`. Choose one binding:

- [LinuxHost.main](../src/std/entry/host_linux.blade) uses `linux` and
  forwards Console calls to standard descriptors. Other services need
  separate bindings. See [NativeHost](../src/std/host_linux.blade).
- [Replay.replay](../src/std/entry/host_mem.blade) uses `(state m)` with
  [MemHost](../src/std/host_mem.blade) and disjoint buffers. This pure
  [test entry](../examples/README.md#replay-with-an-in-memory-console) has no `main`.
  Transfers obey `chunk` and caps of 16 bytes in or 65 out. Fault bits model errors.

`(Console.write-out msg)` makes one attempt. Advance by bytes transferred.
A negative count means failure. Zero means no write progress or EOF
on a nonempty read. [Stream](../src/std/entry/stream.blade) retries short writes.
[Io](../src/std/io.blade) is pure. It parses and formats in memory.
[FdIo](../src/std/fd_io.blade) writes directly to Linux descriptors.

## Values and control flow

| Form | Meaning |
| --- | --- |
| `(let n (len s))` | Infer the binding's type. |
| `(var i u64 0)` | Declare a typed local. |
| `(set! i (+ i 1))` | Assign a writable place. |
| `(var buf (array u8 64))` | Allocate a fixed array. |
| `(put buf i (u8 x))` | Convert and store one element. |
| `(window buf start n)` | Borrow `n` elements starting at `start`. |
| `(ref cursor)` | Reference a place. |
| `(call f x)` | Discard the result of `(f x)`. |

A `(mut-slice T)` can supply a read-only `(slice T)`, not conversely.
Slices copy an address and length. Keep storage alive through all uses,
including returned slices. Index from zero with `(at s i)`. Failed native
index checks exit 255.

Use `when` for guards, `if` for two bodies and `select` for two values.
`cond` takes the first true `on` arm and requires a fallback body.
`for` evaluates its limits once, excluding the upper limit. `while` retests
its condition. Before either body, put `invariant` then `decreases` if needed.
Include the [exit value](../test/blade/audit_proved.blade) in the invariant.

## Records and enums

Give struct size, alignment and field offsets in bytes. Construct in field
order. Access `c.pos` or `(field c pos)`. Optional `inv` follows `layout`
and uses `self`. Check [preservation](architecture.md#struct-invariants)
with `--invariants`.

For `(enum Choice u8 (Skip 3) (Take 251 u64))` construct `(Skip)` or `(Take x)`.
Test `(is choice Take)` before `(payload choice Take)`. Wrong tags exit 255.
[`match`](../test/blade/decisions.blade) evaluates once, covers every variant
once and binds payloads within each `case`. Invalid tags trap. Importing
a payload enum imports its constructors. Use `Phase.Hot` or `(tag Phase Hot)`
for tag-only enums, never as assignment targets.

Direct and boot place a `u8`, `u16` or `u32` tag at offset zero. Payloads
(booleans, integers, `f32`, structs, arrays or slices) start at the largest
tag or payload alignment. Add the largest payload size and round up to
that alignment. `Choice` occupies 16 bytes with payload at offset 8.
Tag-only enums need no payload area.

## Generics

Direct specializes named instances. Audit checks instances, not templates.

### Data types

`(instance Frame Pair u16 u64)` specializes [Pair](../test/blade/generic_types.blade).
Generic structs omit offsets and layout. Align fields in order, then
round size to maximum alignment. Arrays inherit element alignment and
slices align to eight bytes. `Frame` has offsets 0 and 8, size 16,
alignment 8. Instances preserve `inv`. Forward references work. Inline
cycles and records over 65,536 bytes do not.

Instances are distinct types. Supply scalars or named records. Generic
enums need a payload variant. Qualify constructors and variants in `case`,
`is` and `payload` with the instance name.

### Functions

Pass unsigned types or records of primitive scalars and fixed scalar
arrays, then operations in `needs` order. Match signatures exactly.
Operations take these types or booleans by value and may return `unit`.
They and their callees must be read-only. Constant-time instances require
constant-time operations. This does not prove comparator ordering.

Free names resolve in the template module, arguments in the client.
Private helpers may use a subset of parameters by name and kind.
Self-calls retain the instance. Cycles through other instances or operation
arguments fail. See [collections](../test/blade/generics_fn.blade).

## Conditional compilation

This [manifest](../test/conditional/platforms.blade) selects providers for
each platform. The last command runs the native row and prints `portable`.

```sh
m=test/conditional/platforms.blade
build/blade_rel check --manifest "$m" --all-targets
build/blade_rel audit --status --manifest "$m" --target wasm32
build/blade_rel build --manifest "$m" --row native -o build/portable
build/portable
```

### Schema

Use empty exports and imports, one `meta rows` and at least one `meta source`.

- `(row NAME TARGET MODE FEATURE...)` names a unique row. Modes are `dev`,
  `release` and `trace`. Features are distinct `(flag NAME)` or `(cpu NAME)`
  declarations. Targets and CPUs are `x86_64-linux` (`sse2`, `avx2`, `bmi2`),
  `arm64-linux` (`neon`) and `wasm32` (`simd128`).
- `(meta source MODULE "path" PREDICATE)` uses a unique literal path
  relative to the manifest. No `./`, escapes, globs or nested manifests.
  Paths compare lexically. Combine `true`, `(target T)`, `(mode M)`,
  `(cpu F)` and `(flag F)` with unary `not` or binary `and` and `or`.
  Both operands must be valid. Declare each flag in at least one row.
- [Limits](../src/manifest.blade): under 64 KiB, 16,384 nodes, eight rows,
  64 sources, 32 predicate levels and resolved paths under 4,096 bytes.

### Selection

Put options before `--manifest FILE`. Use `--row NAME` or a unique `--target TARGET`.
Only matching files open, in order. Names must match. Missing or conflicting
providers, duplicate imports and cycles fail.

`check` and `audit` also accept `--all-rows` or `--all-targets`. They check
bodies independently per row. All-row checks reject uncovered sources and
compare ordered public headers including constants, effects, contracts and
constant-time policy, not budgets, bodies or proofs. Behavior may differ.

Only `x86_64-linux` rows build. Use `build` for Release or `--mode` matching
the row. Wasm rows reject Linux primitives. Inspection does not test
[cross-target lowering](architecture.md#cross-target-writers).
