# Macros, reflection and Derive

A macro replaces a call with Blade source. The native compiler expands balanced
token sequences before parsing the full modules. It removes macro declarations
and macro exports. Type, capability, loan and resource checks apply to the
expanded code. The verifier checks generated functions and their contracts
just as it checks handwritten code. There is no runtime macro engine or
reflection table. Generated functions, loops and buffers still cost code
space, steps and memory.

## Write a template

Save this module as `counts.blade` and run `blade test counts.blade`.

```blade
(module Counts
  (pure)
  (export main)
  (import)

  (macro total (first (rest more))
    (+ first 0 (splice more)))

  (struct Jobs
    (ready u8)
    (running u8)
    (paused bool))

  (enum Phase u8
    (Idle 1)
    (Busy 2 u64))

  (contract main (params) (returns u64)
    (uses)
    (bounds (stack 512) (heap 0) (steps 1024))
    (ensures (== result 0)))

  (fn main ()
    (let tmp 3)
    (let jobs (Jobs 5 2 true))
    (for-fields Jobs (key ty)
      (when-type ty u8 (body (assert (< jobs.key 10)))))
    (assert (== (total 7) 7))
    (assert (== (total 2 tmp 7) 12))
    (assert (== (field-count Jobs) 3))
    (assert (== (variant-count Phase) 2))
    (assert (== (len (type-name Jobs)) 4))
    (assert (== (len (stringify (concat "sum-" Jobs))) 8))
    (for-variants Phase
      (label tag payload)
      (body
        (assert (== (type-is payload unit) (== tag 1)))))
    0))
```

`total` takes one required argument and a final `(rest more)` parameter.
`(splice more)` inserts zero or more arguments in order. Fixed parameters each
match one form. Parameters must have distinct names. Substitution copies
syntax, not values. Using an argument twice can evaluate it twice. Bind it
with `let` to evaluate it once.

Here `(total 2 tmp 7)` expands to `(+ 2 0 tmp 7)`. The zero keeps the sum
valid even when the argument list ends after `first`.

In a sequence such as a module, function or loop body, a template can emit
several forms directly. A single `(body ...)` wrapper in that position is
flattened. In an expression, multiple template forms become a `body`
expression. For example, this variant binds the first argument locally:

```blade
(macro total (first (rest more))
  (let tmp first)
  (+ tmp 0 (splice more)))
```

The template's `tmp` is distinct from the caller's `tmp`. The expansion is
valid, but the verifier may report `E006` for a local binding inside a
nested expression. Use the single-expression version above when the
argument is used only once.

The expander gives fresh names to simple local `let`, `mut` and `for` binders
other than `_`, including `(let (mut name) ...)`. It rewrites uses in the
template but not names in supplied arguments. It does not freshen function
parameters, declarations or pattern binders. Reserve the prefix `__blade_`
for the compiler.

Parameters can replace call heads and parts of dotted names such as `jobs.key`.
`(concat "sum-" Jobs)` forms the identifier `sum-Jobs`, not a runtime string.
Use identifiers and string fragments containing only ASCII letters, digits,
`-` or `_`. The result must lex as the intended name. `stringify` turns one
symbol into a string literal. A nested `concat` can supply the symbol.

## Reflect on declarations

| Form | Expansion |
| --- | --- |
| `(field-count T)` | Number of fields in struct `T` |
| `(variant-count T)` | Number of variants in enum `T` |
| `(for-fields T (key ty) ...)` | One copy per field with its name and declared type |
| `(for-variants T (label tag payload) ...)` | One copy per variant with its name, numeric tag and payload type, or `unit` for no payload |
| `(type-name T)` | String literal spelling the symbol `T` |
| `(type-is ty u8)` | Boolean literal from comparing the two token sequences |
| `(when-type ty u8 ...)` | Body forms for a match, no tokens otherwise |

Iteration follows declaration order and skips layout and invariant clauses.
It does not expose offsets. Type tests compare spelling, not resolved types.
They do not follow aliases or instantiate generics. In `Counts` only the two
`u8` fields generate comparisons. An erased branch is not typechecked.

## Make names visible

Define a macro at module scope. For use in another module, export its name
and import the provider there. Free names resolve in the caller, not in the
defining module. Export helper macros used by a public template and import
any runtime modules the generated functions need. Export generated functions
explicitly if other modules need them.

Field and variant reflection requires a visible nominal declaration. A local
struct may be private. An imported struct must be exported and have
`(open-record)` immediately after its name. Imported enums must be exported.
An ambiguous name or an inaccessible reflected type fails expansion.

Pass one file per module. With `--std` or `--std-dir` the compiler first lexes
the inputs and parses headers through `import` to find missing modules in the
catalog. Write the imports in the header. Do not depend on expansion to
discover them. `check`, `build` and `test` expand the program.
Raw `fmt` and `core` do not accept top-level macro calls as declarations.
The [configuration example](../examples/derive_config/README.md) uses
`.derive` for these modules. The extension itself has no special meaning.
Its [dispatch macro](../examples/derive_config/records.derive) combines
`for-variants` and `splice` to generate a branch per format in the
[CLI](../examples/derive_config/main.blade).

## Derive functions from a record

Save this module as `jobs.derive`. From the repository root, inspect the
contracts of `Jobs.eq-Job` and `Jobs.json-Job`:

```sh
blade inspect --contracts jobs.derive std/macros/derive.blade
```

```blade
(module Jobs
  (pure)
  (export main)
  (import Derive)

  (struct Job
    (count u8)
    (active bool))

  (derive-eq Job)
  (derive-json Job)

  (contract main
    (params)
    (returns u64)
    (uses)
    (bounds (stack 1024) (heap 0) (steps 281474976710656))
    (ensures (== result 0)))

  (fn main ()
    (mut job (type Job (Job 4 true)))
    (mut other (type Job (Job 4 true)))
    (mut out (type (array u8 64)))
    (assert (eq-Job (ref job) (ref other)))
    (assert (== (json-Job (ref job) out) (len "{\"count\":4,\"active\":true}")))
    0))
```

[Derive](../std/macros/derive.blade) defines macros in Blade. Call them at
module scope. In the following interfaces replace `T` with the declared name.
Use direct field and payload types `bool`, `u8`, `u16`, `u32`, `u64`, `i64` or
`(slice u8)`. Nested records, aliases and other spellings are unsupported.
A missing type case can leave an invalid form in the expansion. Avoid
collisions with generated names, including the private helpers below.
Generated functions declare zero heap. Inspection shows their interfaces,
not proof results. `blade test jobs.derive std/macros/derive.blade` also
requires the generated code to pass verification. If the verifier cannot
translate the body of `json-Job`, it reports `E006` before `main` runs.
A proof of a byte count does not establish a round trip.

### Equality and output

| Call | Generated name and argument types | Result |
| --- | --- | --- |
| `(derive-eq T)` | `eq-T` takes two `(ref T)` values | `bool` |
| `(derive-show T)` | `show-T` takes `(ref T)` and `(mut-slice u8)` | `u64` |
| `(derive-json T)` | `json-T` takes `(ref T)` and `(mut-slice u8)` | `u64` |
| `(derive-csv T)` | `csv-header-T` takes `(mut-slice u8)`. `csv-row-T` takes `(ref T)` and `(mut-slice u8)` | `u64` each |

`eq-T` compares fields. Its contract equates the result to the conjunction of
field tests. Each slice field `key` generates `eq-bytes-T-key`. The helper checks
lengths and compares bytes until a mismatch. Its postcondition says that
success implies equal lengths, not that every byte matches.

All writers take the output buffer last. Supply storage separate from the
input. The result is the number of bytes written without a terminator, or 0
on failure. A short buffer or invalid input can leave partial output. The
postcondition `(<= result (len out))` limits the count, not the encoding.
Writers limit names to 4,096 bytes and each input string to 4,294,967,295
bytes. Byte equality also returns false above that string limit.

Writers use declaration order, decimal integers and lowercase booleans.

- Show emits `Job{count=4, active=true}` with raw string bytes.
- JSON emits a compact object. It validates UTF-8 and escapes quotes,
  backslashes and control bytes.
- CSV emits a header or one row with CRLF. A comma, quote, CR, LF or tab
  triggers quoting. Embedded quotes double. The writer does not validate
  the character set accepted by a particular CSV reader.

### Decode JSON

`(derive-json-decode T)` generates `json-decode-T` and the helper `json-text-T`.
Import `Derive`, `Json` and `Io`. Supply `Utf8` for `Json` or use `--std`.
Pass the input `(slice u8)`, destination `(mut-ref T)` and byte pool
`(mut-slice u8)` in that order. The `u64` result is the full input length on
success or 0 on failure. The postcondition is `(<= result (len src))`.

Supply one flat object of up to 65,536 bytes. Each field must occur once, in
any order. Unknown keys, missing or duplicate keys, type mismatches and
out-of-range integers fail. Integer fields require decimal integer tokens.
Decoded keys fit in 4,096 bytes. A 64-bit presence mask limits the record to
64 fields.

Strings borrow the pool. Reserve space for the sum of their decoded UTF-8
lengths. The decoder handles escapes and surrogate pairs. Keep the pool alive
while using the record. The decoder commits fields only on success, but a
failure can modify the pool. Use a fresh pool to preserve old string data.

### Parse options

`(derive-cli T)` generates an open record `CliArg-T` with `begin` and
`size` fields of type `u64`. Each pair selects one argument in a shared
byte buffer. Pass `cli-parse-T` the `(slice CliArg-T)` without the program
name, a `(mut-ref T)` initialized with defaults and the buffer as a
`(slice u8)`, in that order. Its `bool` result reports success. Its
postcondition says that success implies at most 128 argument tokens.
Only the first 64 fields have presence bits.

- A boolean takes `--field` without a value and becomes true. Other options
  take `--field value` or `--field=value`. Use the latter for a string starting
  with `--`. Strings borrow the original argument bytes.
- Integers take up to 20 decimal characters including an optional minus sign
  for `i64`. Field names are case-sensitive and limited to 4,096 bytes.
- An unknown or repeated option, empty or missing value, invalid number or
  overflow returns false without updating the record. Omitted fields retain
  their defaults.

`cli-help-T` takes the program name `(slice u8)` and output `(mut-slice u8)`.
It follows the `u64` writer contract. It prints a usage line and one line per
option with LF endings. Declare a `help` field to parse `--help` and call the
writer yourself.

### Compare and display enums

`(derive-enum-eq T)` generates `eq-T` taking two `T` values by value. It returns
`bool` by matching the variants and comparing any payloads. Slice payloads use
`eq-bytes-T-label`. Proof replay cannot establish general equality through
these matches. The function has resource bounds but no postcondition.
Keep it private if you use `--require-export-evidence`.
The [enum tests](../test/blade/language/macro_derive_cli_enum.fixture)
exercise different tags and payloads.

`(derive-enum-show T)` generates `show-T` taking `T` by value and an output
`(mut-slice u8)`. The wrapper checks the byte count from `render-T` and follows
the `u64` writer contract. It prints `Idle` or `Busy(2)` with raw string bytes
for slice payloads.

## Expansion limits

The [expander](../compiler/syntax/expand.blade) applies these limits to the
whole compilation, including modules loaded from the catalog.

- At most 128 files and 4,096 indexed macro, struct and enum declarations in
  total. The combined source and each rewritten version must be smaller than
  2,097,152 bytes.
- At most 262,138 indexed lexer tokens per pass. The 262,144-slot workspace
  reserves the first slot and requires more than four slots of headroom.
- A budget of 262,144 template token visits and copied argument tokens across
  all passes. Each template rendering has 64 binding slots shared by
  parameters and fresh locals. Each reflection iteration starts a new set of
  slots including its binders.
- At most 32 changing passes. Nested calls and reflection can use separate
  passes. Cyclic expansion fails even if the output stops growing.

Reflection has no separate field or variant count limit. A wide type can
exhaust expansion space, the ordinary compiler limits or a generated
function's resource bounds before it reaches a library limit.
