# Blade source language

Use [S1](../grammar/blade.ebnf) for the complete syntax. [Core](../grammar/blade_core.ebnf)
excludes vector types. Each [compiler pipeline](architecture.md) accepts a
different subset. This guide uses the native x86-64 compiler, Direct.

## A complete program

After [building the compiler](../README.md#build-and-run), save this as
`build/demo.blade`:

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
./check.sh --built build build/demo.blade
build/blade_rel audit --strict build/demo.blade
build/blade_rel build --nonfunc build/demo.blade -o build/demo
status=0
build/demo || status=$?
printf '%s\n' "$status"
```

The program returns 9 as its exit status. The source audit proves
`(== result 9)`. It leaves the bounds marked `[unproved]` because the
[resource checks](architecture.md#resource-checks) run during the build.

## Modules and functions

Write one module per file. List exported names, then imported **modules**,
even when either list is empty. Put any `axiom` declarations immediately
after `import`. Even a `meta` declaration ends the axiom section. Axioms
are assumptions. The [trust report](architecture.md#source-audit) includes
assumptions from imported modules.

Pass the files for all imports, including [standard library](../src/std/)
modules, to `build`. A native executable needs one exported `main` with no
parameters and a `u64` result. Libraries need no entry point for `audit`.

To keep a module free of ambient effects, put `(pure)` immediately after
its name. This example reads only the caller's buffer:

```blade
(module Size
  (pure)
  (export size)
  (import)

  (fn size (params (s (slice u8))) u64
    (uses (read s))
    (bounds (stack 64) (steps 64))
    (spec
      (ensures (== result (len s))))

    (body
      (return (len s)))))
```

`build`, `check` and `audit` enforce the [purity boundary](architecture.md#sans-io)
across calls, including calls into unmarked modules. Supply all imported
modules to these commands. Pure functions can update explicit `write`
parameters. They cannot read the clock, allocate heap memory or do I/O.
Move those operations into a separate driver. `core` and `fmt` only check
syntax. The bootstrap interpreter erases the marker without checking it.

Write operators first: `(+ x 1)`, not `x + 1`. Source is ASCII. Integers
use decimal without leading zeros or hexadecimal with `0x`. Byte strings
support `\n`, `\"` and `\\`. Use `(meta purpose "...")` for a module note.
There is no comment syntax. `build/blade_rel fmt FILE` prints canonical
source without changing the file.

Function clauses follow a fixed order. For example, this
[checked helper](../test/multimodule/checked.blade) reads one byte:

```blade
(fn fetch (params (s (slice u8)) (i u64)) u64
  (uses (read s))
  (bounds (stack 64) (heap 0) (steps 64))
  (spec
    (requires (< i (len s)))
    (ensures (<= result 0xffffffffffffffff)))

  (body
    (return (at s i))))
```

1. Give the name, optional [generic parameters](#generics), typed parameters
   and result type. Use `unit` for no value.
2. Optional metadata comes next. `(meta ct true)` requests the native
   [constant-time policy](architecture.md#native-image-audit).
3. `uses` declares capabilities such as `(read s)`, `(write out)`, `linux`
   or `(trust name)`. Omission declares none.
4. `bounds` requires `stack` and `steps`. The heap budget defaults to zero.
5. `spec` gives the caller's obligations (`requires`, default true) and
   the function's promises (`ensures`, required in a spec). Use `result`
   for the returned value and `(old x)` for the input state. Source audits
   require a spec on every exported function.
6. Optional `proof` steps precede the `body`. A proof hint such as
   `(by cases)` does not establish a contract by itself.

## Effects and handlers

An effect names an interface, not an implementation. Export and import
it as a whole. For example, [Services](../test/blade/effects_services.blade)
exports the following interface:

```blade
(effect Clock
  (op tick (params) u32))
```

Invoke an operation with `(Clock.tick)` or use `(call Log.record x)` to
discard the result. A function must declare all unhandled effects in
`uses`, including those required by functions it calls and those in dead
branches. For example, [App](../test/blade/effects_app.blade) declares
`(uses Console Clock Log)`. An operation can declare `read` and `write`
access to its parameters. Each aggregate parameter needs exactly one
such declaration.

`handle` supplies implementations for one expression and its transitive
calls. It yields the value of that expression. For example, this handler
makes a call to `Clock.tick` return 5:

```blade
(handle (Clock.tick)
  (with Clock
    (op tick (params) u32
      (body
        (return 5)))))
```

Provide each operation once. Match its parameter names, order, types and
result. A method inherits the operation's access declarations. Its `return`
resumes the caller with the result. The nearest handler wins. Methods
see only handlers outside the entire `handle` group. An inner method can
therefore forward to an outer implementation of the same effect. See
[Wire](../test/blade/effects_wire.blade) for two ways to run `App.app`.

Use `(with Lamp (state s) ...)` to give the methods exclusive access to
an existing struct variable or writable `(ref State)` parameter. The
[Counter example](../test/blade/effects_loanentry.blade) updates a field
through this reference. The subject cannot access `s` directly or pass
an alias as an argument. Methods cannot capture other locals, rebind `s`
or keep the reference. Stateful methods must return a primitive value or
`unit`. The caller can use the updated state after the expression returns.

There is no default handler. An executable must close every effect.
An interface grants no ambient capability. A handler that uses Linux
needs `linux` in the enclosing function's `uses`. A pure module may
export interfaces but not functions with unhandled effects. Its private
helpers may require effects if all bindings satisfy the
[purity checks](architecture.md#sans-io).

Within a method, `(escape value)` completes the enclosing `handle` instead
of resuming the operation. Its value must match the subject's result,
not the operation's. For example, a `unit` check can end a `u32` computation:

```blade
(handle (parse input)
  (with Fail
    (op stop (params (code u32)) unit
      (body (escape code)))))
```

The caller continues after that expression. The handler skips the
remainder of the subject, even across intermediate calls. It does not
undo previous writes. The state loan ends on either exit. A forwarded
operation can complete an outer handler rather than the nearest one.
See [nested exits](../test/blade/effects_nested.blade) and the
[stateful example](../test/blade/effects_abort.blade). Answers must be
integers, booleans or `unit`. Constant-time code cannot escape.

An operation can include a `spec` after its access declarations:

```blade
(effect Step
  (op advance (params (x u32)) u32
    (spec
      (requires (<= x 10))
      (ensures (<= result 11)))))
```

The caller must prove `requires` at each operation call. Each method must
prove `ensures` for every normal return under those preconditions. A
missing return has the usual zero result. Escaping does not establish an
operation postcondition. Use comparisons on unsigned arguments, slice
lengths and the result. A precondition compares an argument or length
with a literal. The contract cannot refer to handler state or call an
opaque predicate. See the [checked call](../test/blade/effects_contract.blade)
and [length example](../test/blade/effects_lengths.blade).

Use `build` for native executables or `build --target=wasm32` and
`build --target=arm64` for a closed, single-file module. The portable
subset uses `u32`, `bool` and `unit` answers. Give a stateful handler a
writable record parameter, not a local record. Declare `(meta checked-slices
true)` when passing slices. Export ordinary functions, not interfaces or
open rows. ARM64 requires just `run`. See the [portable parser](../test/blade/effects_portable.blade)
and [target limits](architecture.md#portable-effects).

The portable subset excludes imports, generics, `(pure)`, constant-time
metadata, raw memory operations and host capabilities. The certificate
commands `dev` and `release` do not accept effects.

## Values and control flow

| Form | Meaning |
| --- | --- |
| `(let n (len s))` | Bind an expression and infer its type. |
| `(var i u64 0)` | Declare a typed local with an initial value. |
| `(set! i (+ i 1))` | Assign to a local or another writable place. |
| `(var buf (array u8 64))` | Allocate a fixed array. |
| `(put buf i (u8 x))` | Write an element with an explicit integer conversion. |
| `(window buf start n)` | Borrow `n` elements starting at `start`, not ending at `n`. |
| `(ref cursor)` | Take a reference to a place. |
| `(call f x)` | Invoke a function as a statement. Use `(f x)` for its value. |

A `(slice T)` is read-only. A `(mut-slice T)` can supply a read-only
parameter, not the reverse. Slices copy an address and length, not the
elements. Keep the storage alive throughout every use, including uses via
a returned slice. Indexing starts at zero. A failed native index guard
exits with status 255.

Use `(when test (body ...))` for a guard and `(if test (body ...) (body ...))`
for two branches. `(select test a b)` chooses a value. For more branches,
`cond` takes the first true `on` arm and requires a final fallback body:

```blade
(cond
  (on (< x 8) (body (return x)))
  (body
    (return 7)))
```

`for` takes a start and an **exclusive** limit. Direct evaluates both
once. `while` retests its condition. Either loop can put an `invariant` and
a `decreases` expression before the body. For example, this
[counting loop](../test/blade/audit_proved.blade) includes the exit value
in the invariant:

```blade
(while (< i n)
  (invariant (<= i n))
  (decreases (- n i))
  (body
    (set! i (+ i 1))))
```

## Records and enums

A struct gives its size, alignment and field offsets in bytes. Construct
values in field order. Read or assign `c.pos` or `(field c pos)`. An
optional `inv` follows the layout and refers to the object as `self`. Use
`build --invariants` to check [preservation](architecture.md#struct-invariants).

```blade
(struct Cursor (layout 16 8)
  (inv (<= self.pos self.end))
  (pos u64 0)
  (end u64 8))

(enum Choice u8
  (Skip 3)
  (Take 251 u64))
```

Construct `(Skip)` or `(Take x)`. `(is choice Take)` tests the tag.
`(payload choice Take)` extracts the value or exits with status 255 if
the tag differs. A variant without a payload has no value to extract.
Use `match` to evaluate the input once and cover each variant exactly once:

```blade
(match choice
  (case Take value (body (return value)))
  (case Skip (body (return 0))))
```

The payload binding belongs to its case. An invalid tag traps. Direct
lowers `cond` and `match` to branches before resource checks. See the
[branch tests](../test/blade/decisions.blade) and [RPC](../examples/sans_io/rpc.blade).

- For tag-only enums, use `Phase.Hot` or `(tag Phase Hot)` as a value, not
  an assignment target. A dot in an ordinary declared name need not mean
  a field or tag.
- Importing an exported payload enum brings its constructors into scope.
  Choose distinct names. Payloads can be booleans, integers, `f32`, structs,
  fixed arrays or slices. Constructors copy arrays and structs inline.
- Direct and boot put a `u8`, `u16` or `u32` tag at offset zero. A payload
  starts at the largest alignment of the tag and payloads. Add the largest
  payload size and round up to that alignment for the stride. `Choice` uses
  16 bytes with its payload at offset 8. Tag-only enums need no extra area.

## Generics

Direct specializes named instances before checking functions. Templates
have no runtime representation. Boot and the other backends do not
implement this feature. Use `audit --status` to inspect generated layouts
and distinguish concrete contracts from unverified templates.

### Data types

```blade
(struct Pair (generic L R)
  (left L)
  (right R))

(enum Option (generic T) u8
  (None 0)
  (Some 1 T))

(instance Frame Pair u16 u64)

(instance Event Option Frame)
```

Use `(Event.Some (Frame 7 42))`. Qualify variants with the instance name
in `case`, `is` and `payload` too. Each instance names a distinct type, even
with identical arguments. Supply scalars or named records, not operations.
An enum template needs at least one variant with a payload.

Omit layout and offsets in generic structs. Direct aligns fields in order
and rounds the size up to the largest field alignment. Arrays inherit element
alignment and slices align to eight bytes. `Frame` has offsets 0 and 8,
size 16 and alignment 8. Forward references work, but inline cycles and
records over 65,536 bytes fail. Instances retain `inv` clauses. See the
[templates](../test/blade/generic_types.blade) and [client](../test/blade/generic_types_run.blade).

### Functions

```blade
(fn earlier (generic T (needs lt (params (x T) (y T)) bool))
  (params (a T) (b T)) bool
  (bounds (stack 256) (steps 128))

  (body
    (return (lt a b))))

(fn less32 (params (a u32) (b u32)) bool
  (bounds (stack 32) (steps 16))

  (body
    (return (< a b))))

(instance earlier32 earlier u32 less32)
```

Call `earlier32`, not `earlier`. Supply type names first, then operations in
`needs` order. Type arguments are unsigned integers or records of primitive
scalars and fixed arrays of primitive scalars. Operations take these values
or booleans by value and may also return `unit`. Signatures must match
exactly. Operations and their callees must be read-only. A `ct` instance
requires `ct` operations. None of this proves that `lt` defines an ordering.

Free names resolve in the template's module and arguments in the consuming
module. A private helper can use a subset of the template's parameters by
name and kind. Self-calls target the same instance. Cycles through other
instances or operation arguments fail. The [collection example](../test/blade/generics_fn.blade)
uses this pattern for sorting and searching.

## Conditional compilation

An S1 manifest replaces the file list. Each row selects whole modules
before Direct resolves names, trust and proofs. For example, the
[platform manifest](../test/conditional/platforms.blade) selects different
providers of `Sys.send` while [Io](../test/conditional/io.blade) always
imports `Sys`.

```sh
m=test/conditional/platforms.blade
build/blade_rel check --manifest "$m" --all-targets
build/blade_rel audit --status --manifest "$m" --target wasm32
build/blade_rel build --manifest "$m" --row native -o build/portable
build/portable
```

The native program prints `portable`. A minimal manifest with two choices
for one module looks like this:

```blade
(module Choices
  (export)
  (import)

  (meta rows
    (row local x86_64-linux dev)
    (row fast x86_64-linux release (cpu avx2) (flag simd)))

  (meta source Scan "wide.blade" (and (cpu avx2) (flag simd)))

  (meta source Scan "base.blade" (not (and (cpu avx2) (flag simd)))))
```

### Schema

Use empty exports and imports, one `meta rows` and at least one `meta source`.
There is no default row or automatic combination of options.

- `(row NAME TARGET MODE FEATURE...)` has a unique name, mode `dev`,
  `release` or `trace`, and zero or more distinct `(cpu NAME)` or
  `(flag NAME)` features. CPUs describe the deployment, not the build host.
- Targets and CPUs are `x86_64-linux` (`sse2`, `avx2`, `bmi2`),
  `arm64-linux` (`neon`) and `wasm32` (`simd128`).
- `(meta source MODULE "path" PREDICATE)` names a module other than the
  manifest. Paths are unique literals relative to the manifest directory.
  Use `dir/file.blade`, not `./dir/file.blade`. No escapes, glob expansion
  or nested manifests. Path comparisons are lexical, not inode checks.
- Predicates are `true`, `(target T)`, `(mode M)`, `(cpu F)`, `(flag F)`,
  unary `not` and binary `and` or `or`. Both operands must be valid. An
  absent feature is false. At least one row must declare each named flag.
- [Manifest](../src/manifest.blade) accepts fewer than 64 KiB, up to 16,384
  nodes, 8 rows, 64 sources and 32 predicate levels. Resolved paths must
  be shorter than 4,096 bytes. Direct's limits apply separately to each row.

### Selection

Put build or audit options before `--manifest FILE` and choose one selector:

| Selector | Effect |
| --- | --- |
| `--row NAME` | Select one declared row. |
| `--target TARGET` | Select the only row with that target. Ambiguity fails. |
| `--all-targets` or `--all-rows` | Inspect every row with `check` or `audit` only. |

Direct opens matching files in manifest order. Each must declare the named
module. Multiple matches for one name, missing providers for imports,
duplicate imports and import cycles fail. Inactive files stay unopened.

Unlike a plain syntax check, manifest inspection runs Direct's body checks
in scratch space. It permits libraries, publishes no image and uses a fresh
context per row. All-row inspection rejects uncovered sources and compares
ordered public headers, including constants, CT policy and contracts but
not concrete budgets, bodies or proof steps. Equal headers do not establish
equivalent behavior.

Manifest builds require `x86_64-linux`. `build` requires a Release row and
`--mode=...` must match the selected mode. ARM64 and Wasm rows support
inspection only. Wasm rows reject Linux primitives. Use the separate
[cross-target commands](architecture.md#cross-target-writers) to test
backend support.
