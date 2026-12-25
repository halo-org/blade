# RFC: Reuse in Blade without runtime dispatch

**Proposed, not implemented.** Use the existing I/O library. Try a smaller
canonical layout for guards. For one algorithm over two or more types, try
explicit instances of generic **functions**. Pass operations such as `lt` by
name at compile time. Do not add a general compile-time evaluator or change
the enum ABI to get a generic sort.

The distinction matters. FizzBuzz mostly needs a decimal writer, not a type
parameter. Sort needs both an element type and an ordering. Ring needs a
storage decision before replacing a single type name.

## Three experiments

Measurements use `da1843e`. Lines include blank lines. Current S1 counts use
`build/blade_rel fmt`. Proposed counts are for scratch rewrites, not output
from a compiler that supports the new forms. None of the examples changes
[Core](../grammar/blade_core.ebnf) or the [verification gates](architecture.md).

### 1. FizzBuzz: how much does a new branch form buy?

Print 1 through 100, each followed by a newline. The standalone version has
a checked single write (`send`) and a three-byte decimal routine for 1..100.
Its loop dispatch takes 13 lines:

```text
(if (== (% i 15) 0)
  (body
    (call send "FizzBuzz"))
  (body
    (if (== (% i 3) 0)
      (body
        (call send "Fizz"))
      (body
        (if (== (% i 5) 0)
          (body
            (call send "Buzz"))
          (body
            (call decimal i)))))))
```

The standalone program drops from 55 to 49 lines using two flags and
`(select fizz (select buzz "FizzBuzz" "Fizz") "Buzz")` inside a branch
for `(or fizz buzz)`. A proposed `cond` takes five dispatch lines instead
of 13, for 47 total. Evaluate tests once, left to right, stopping at the
first true one. Require the final `body`. Lower to nested `if` with the
same branch scopes and costs.

```text
(cond
  (on (== (% i 15) 0) (body (call send "FizzBuzz")))
  (on (== (% i 3) 0) (body (call send "Fizz")))
  (on (== (% i 5) 0) (body (call send "Buzz")))
  (body (call decimal i)))
```

The larger saving needs no new syntax. [FizzBuzz](../examples/fizzbuzz.blade)
is 29 lines using the shared [Io](../src/std/io.blade) module (168 lines,
not charged to each client). It writes Fizz and Buzz independently, checks
all writes and returns 1 on failure. The proposed guard layout below gives
**21 client lines** without changing its AST:

```text
(module FizzBuzz
  (export main)
  (import Io)

  (fn main (params) u64
    (uses linux)
    (bounds (stack 320) (steps 60129542245708))
    (spec
      (ensures (<= result 1)))

    (body
      (for n 1 101
        (body
          (let fizz (== (% n 3) 0))
          (let buzz (== (% n 5) 0))
          (when (and fizz (not (write-str 1 "Fizz"))) (body (return 1)))
          (when (and buzz (not (write-str 1 "Buzz"))) (body (return 1)))
          (when (and (not (or fizz buzz)) (not (write-u64 1 n))) (body (return 1)))
          (when (not (write-str 1 "\n")) (body (return 1)))))

      (return 0))))
```

Both standalone versions and the 29-line client passed `--nonfunc` in Dev
and Release and printed the exact 100 lines. The client also returned 1 on
`/dev/full`. Audited `build --nonfunc` and subsequent `verify` passed. The
21-line layout gave identical audited bytes. Raw Release images ran but
`verify` returned 8. These are not CT examples.

Io already shares `format-number` across decimal and hex. Widen narrow
unsigned values at the call. Keep signed magnitude handling, including the
signed minimum, in the signed wrapper. A generic `Display` still needs a
written-length contract, scratch capacity, radix, sign and short-write
policy. Keep formatting separate from fd effects.

### 2. Ring and Sort: measure the second type

[Ring](../src/std/ring.blade) uses two `u64` metadata words followed by 64
values. Replacing `u64` throughout makes the head and count into elements too.
[Sort](../src/std/sort.blade) uses `u32` comparisons in both partition and
search. Replacing `u32` with a record does not define its order.

```text
(let tail (& (+ head size) 63))
(put r (+ 2 tail) x)
(put r 1 (+ size 1))
(return true)
```

Instead, split the cursor from the caller's 64 cells. Keep the full/empty
checks. Here is the corresponding successful insertion:

```text
(put cells (& (+ r.head r.size) 63) x)
(set! r.size (+ r.size 1))
(return true)
```

Use `pop(r, cells, out) -> bool` with one disjoint output cell. On empty,
return false and leave it untouched. This is a new API, not an ABI-compatible
change to `Pop`. For sort, change `(< x pivot)` and `(> x pivot)` to
`(lt x pivot)` and `(lt pivot x)`. After lower bound, first check that
`lo` is in range, then test `(not (lt key (at a lo)))`. Equal keys need
not have equal payloads. Equality means neither direction is less. Require
a strict weak order. A boolean signature alone does not prove that law.

For example, the wrapper around the partition helper becomes a template.
Its caller still writes `(call quicksortItem items)`. The bounds here are
those of the original sort, **not** validated costs for an arbitrary `T`.

```text
(fn quicksort
  (generic T (needs lt (params (x T) (y T)) bool))
  (params (a (mut-slice T))) unit
  (uses (write a))
  (bounds (stack 4128) (steps 67108880))
  (spec
    (requires (<= (len a) 1024))
    (ensures (sorted lt a) (permutation (old a) a) (no_index_overflow (len a))))
  (proof
    (by sort_range))

  (body
    (call sort_range a 0 (len a))
    (return unit)))

(instance pushItem push Item)

(instance popItem pop Item)

(instance quicksortItem quicksort Item ltItem)

(instance binary_searchItem binary_search Item ltItem)
```

The ring functions need just `(generic T)`. The study kept one `Cursor`
(head and size), one `Item` (key and ticket), both pairs of `u64`, and one
concrete comparator per type. It used six functions per type: `push`, `pop`,
`swap`, `sort_range`, `quicksort` and `binary_search`. A zeroed cursor is empty.
The concrete versions use direct named comparator calls too.

| Types in one module | Concrete S1 lines | Proposed lines | Raw Release ELF bytes with tests |
| --- | ---: | ---: | ---: |
| `u32` | 178 | 198 | 2,434 |
| plus `u64` | 346 | 213 | 4,637 |
| plus `Item` | 518 | 228 | 7,137 |

For the proposed count, format one copy with `T` as a name, put `generic`
and `params` on separate lines, then add four public `instance` declarations
per type with normal declaration spacing. The three-type count is 32 lines
of module, records and comparators, 173 of templates and 23 of bindings.
The ELF column measures **concrete** expansions and their growing drivers.
Sharing source does not share native code.

The test drivers started at head 42, pushed the 64 keys `13*i mod 64`,
checked full, popped in FIFO order, sorted and searched every key. For
records they checked `ticket = key + 10` and searched with a different
ticket. All three concrete configurations ran in both native modes.
The ring-only driver passed `build --nonfunc`. The sort study did **not**:
strict checking rejected `while` (51), and both raw images failed `verify`
(8). The original sort also fails strict checking on this revision. Keep
those refusals. Do not ship an instance as verified on the basis of its runs.

### 3. Direct: reduce vertical space without new syntax

[Direct.proof-error](../src/direct.blade) takes 39 lines. A conservative
formatter rule makes it 23. For example, six lines become two:

```text
(when (== goal 34)
  (body
    (call write 2 "requires ")))
(when (== goal 35)
  (body
    (call write 2 "ensures ")))
```

```text
(when (== goal 34) (body (call write 2 "requires ")))
(when (== goal 35) (body (call write 2 "ensures ")))
```

In [Fmt.emit](../src/fmt.blade), keep a `when` flat only if the body contains
one `call`, `return`, `set!`, `put` or `assert` and the whole line fits 88
columns, including indent and trailing closes. Otherwise use normal layout.
Use the same rule inside new arms. Decide from the tree, never input spacing.
Keep blank lines after loops followed by another statement. No second style.

Simulating this rule on all 28 modules under `src/` flattened 1,678
sites. Lines fell from **23,582 to 20,226** and bytes from 747,512 to 706,804.
Direct alone went from 9,477 to 8,101 lines. Formatting the copies with the
current compiler reproduced every original. Compiling the 19 top-level
copies with `boot.lisp` and with Direct produced byte-identical `blade0`,
Dev and Release images. This measures whitespace, not less logic or faster
compilation. A real change needs one coordinated reformat, fixture updates
and round-trip checks. Review the diff separately from semantic changes.

## Smallest useful language changes

These are independent edits to both [S1](../grammar/blade.ebnf) and Core,
not one release. Add alternatives to `stmt` and `decl`, replacing the old
`fn` alternative. Keep the other productions, including `bounds`.

```ebnf
stmt       ::= "(cond" arm+ body ")" | "(match" name variantarm+ ")"
arm        ::= "(on" expr body ")"
variantarm ::= "(case" name name? body ")"
decl       ::= "(fn" name formals? params type meta? uses? bounds spec? proof? body ")"
             | "(instance" name name name+ ")"
formals    ::= "(generic" name+ need* ")"
need       ::= "(needs" name params type ")"
```

[The independent predictor](../test/predict.py) found no LL(1) conflicts
in either scratch grammar. The table shows full S1, counting named rules
including lexical rules, not the alternatives or generated repetition rules.

| Change from base | Rules | Tokens | States × column classes | Sparse edges |
| --- | ---: | ---: | ---: | ---: |
| Base | 33 | 73 | 71 × 50 | 242 |
| `cond` | 34 | 75 | 73 × 52 | 246 |
| `match` | 34 | 75 | 76 × 52 | 250 |
| Both | 35 | 77 | 78 × 54 | 254 |
| Generic functions alone | 35 | 76 | 79 × 53 | 257 |
| All three | 37 | 80 | 86 × 57 | 269 |
| Also allow `formals?` after struct and enum names | 37 | 80 | 88 × 57 | 276 |

The first limit is **not** 45 productions. [Parse](../src/parse.blade) uses
one-byte indices into sparse edge triples. Generic functions alone overflow
the 255-edge limit. Use wider row offsets or checked per-row counts. Keeping
`body` also matters: replacing the `on` body with `stmt+` gives 268 edges
for `cond` alone. The expanded action array for all three grows from 3,550
to 4,902 `u32`s, 5,408 extra bytes on the parser stack. Recompute caller
peaks, not just Parse's bound.

Append fused heads without shifting existing token IDs. Check compatibility:
a new head may have been a user function or a field. In [Lex](../src/lex.blade)
`match` collides with `ref`. For the 73 proposed heads,
`(54*length + ((244*first) XOR last)) mod 256` gave distinct slots. Move
the empty-slot sentinel away from row 69, still compare the full bytes and
regenerate both native and host table checks. A conflict-free grammar alone
does not validate the lexer, table encoding or bootstrap.

### Control flow and local forms

- **Match a local, not a call.** Bind `(let front (pop r))` once. Check the
  enum owner, each variant exactly once, and one local binder exactly when
  the variant carries a payload. Lower to `is` tests and a guarded `payload`
  in its own scope. Reject unknown, repeated or missing variants. Retain an
  invalid-tag trap even for exhaustive cases. Start with payload enums since
  Direct reduces tag-only enums to scalars. Example:

  ```text
  (match front
    (case Empty (body (return false)))
    (case Value x
      (body
        (put out 0 x)
        (return true))))
  ```

- **Keep `let` and `select` for expressions.** Use `var` when the type or
  initialization matters. A general expression block needs value joins,
  lifetime rules and new return paths. A `select` is not a CT promise.
- **Use `for i 0 (len xs)` and `window` first.** If adding `(each i x xs …)`,
  restrict `xs` to a stable local. Bind the index and a read-only element
  per iteration. Keep bounds checks, rank, invariant, copy cost and slice
  lifetime visible. Defer mutable iterators and implicit references.
- **Use existing constructors and dotted places.** Prefer `(Item k t)` and
  `(set! r.size n)` to a record update expression. A named update needs
  evaluation order, duplicate-field rejection, copy accounting and an
  invariant check. Never expose a partially initialized record.
- **Defer `try`.** In [Arena.pool-init](../src/arena.blade), a candidate
  `(try status Result.Ok)` would return the already evaluated status on
  failure. Require the same nominal error type and check the caller's post
  on that exit. No automatic conversion, cleanup or exception mechanism.
- **Keep the current defaults.** Omitted `uses` is empty, heap is zero and
  CT is off. Infer suggestions in tooling, not silent stack or step limits.

## Instantiation and verification

Use **monomorphization**: generate one ordinary function for each distinct
set of concrete arguments. The type parameter supplies representation.
The static function parameter supplies behavior. Neither requires dispatch
at runtime. This checks the instances requested, not a universal theorem
about every possible type.

1. **Resolve explicit instances.** `(instance name template T op)` binds an
   ordinary callable name. Resolve arguments in declaration order: type
   names, then operation names. A provider can export a template and a
   consumer can instantiate it for a private type without creating a reverse
   import. Check arity and visibility. Start with unsigned scalars and
   fixed-layout records of scalars. Reject implicit type arguments,
   overloads, closures and computed types. A `needs` operation is a direct
   function with the exact substituted signature. Initially allow only
   read-only, non-escaping operations with no allocation or I/O. Check the
   body and transitive calls, not just the declared `uses`. Reject if the
   restrictions cannot be established.
2. **Specialize before proving.** Keep parsed nodes for formatting. Build
   ordinary concrete declarations before Direct's binding, profile selection,
   cost walk, cache preparation and preflight. Resolve free names at the
   definition and actuals at the instance. Use symbol identities, not text
   replacement. Substitute in types, code, specifications and proofs.
   Private helpers may take a subset of the formals. `swap` needs only `T`,
   `sort_range` needs `T` and `lt`. Reuse the same instance for self-calls.
   Reject changing type arguments on recursion and unsupported cycles.
3. **Bound expansion.** Intern by defining declaration, concrete nominal
   types and operation identities. Traverse roots in declaration order,
   helpers in first-use order. Charge each clone against fixed node, name,
   declaration and code limits before writing. Direct currently reserves
   4,096 declaration slots and uses 18-bit node links. Reject overflow. No
   runtime type descriptors, dictionaries, hidden allocations or fallback
   dispatch. Keep the ordinary compile path free of expansion buffers.
4. **Check each instance.** Keep literal stack, heap and step ceilings as
   hard template caps. Reject a larger instance, never raise its caps
   automatically. Account for aligned locals, aggregate copies, live call
   arguments, comparator costs and recursion, not just `sizeof(T)`. Recheck
   layout, positivity, access guards, calls, returns, ranks and `--nonfunc`
   on the expansion. A value parameter may point to caller storage. Never
   assume disjointness because formal names differ. Replay generated
   obligations in Kernel. Report unproved laws such as transitivity as
   assumptions. An uninstantiated template has no machine proof.
5. **Preserve the machine policy.** Carry CT metadata to each concrete
   function. Require CT operations in CT instances. Branches on secrets,
   including tags and comparator results, are not made public by lowering.
   Verify each emitted Dev and Release image with TVal. Compare traces at
   equal public lengths as a regression test, not as a substitute. For the
   compiler itself, remeasure exact stage-0 CFG peaks. If two instances
   need different bounds, one maximum cannot satisfy the exact audit. Keep
   them concrete until each can declare its own checked bound.
6. **Cache the code actually checked.** [Cache](../src/cache.blade) uses
   `.biface` and `.bproof`, not `.bapi`. It can skip opaque bodies but hashes
   single-return bodies used in caller proofs. Version the format. Include
   the entire exported template and reachable private helper bodies, even
   multi-statement ones, in the interface digest. Include ordered instance
   keys, actual operation dependencies, layouts, contracts, expansion version
   and profile in the consuming proof identity. Preserve transitive trust
   and private assumptions in `audit`. Change an actual, template body or
   private helper and invalidate affected clients. Replay certificates on
   hits and reject corrupt records.
7. **Protect bootstrap.** [boot.lisp](../boot/boot.lisp) reads params and
   result by position. Erasing proofs does not resolve `T`, sizes or calls.
   Start outside `src/*.blade` with an explicit unsupported-form error in
   boot and unsupported backends. Before self-use, lower branch forms and
   expand concrete declarations before boot registration, then erase as
   usual. Require boot parity, byte-exact Dev and Release fixed points and
   identical diagnostics on invalid instances where checks are shared.

## Which abstractions justify their cost?

For a hash table, a second static operation such as
`(needs hash (params (key T)) u64)` requires an additional law: equivalent
keys must hash alike. An `Ord` or `Hash` concept could name a shared set of
signatures and laws, but method lookup alone would not discharge them.
Use an explicit list until several APIs need exactly the same set.

[Slab.Page](../src/std/slab.blade) and Ring.Pop resemble options. Linux's
[SysResult](../src/std/linux.blade) carries a value on both paths. Arena's
`Result` is a tag-only `u32` status. Direct and boot agree on the
[layout of concrete payloads](architecture.md#payload-enums). A generic
`(enum Outcome (generic T E) u8 (Ok 0 T) (Err 1 E))` would need to resolve
constructor types and compute that layout for each instantiation. Likewise
`(struct Ring (generic T) …)` cannot assume one literal layout for inline
cells of every width. Keep explicit layouts, separate slices and distinct
status types until a concrete user needs more.

Arena and Pool already share byte spans and strides. A typed wrapper could
check that stride matches width, alignment suffices, capacity fits and the
span cannot outlive the arena. A type parameter proves none of those facts.
Direct.equal, Main.equal-bytes, Cache.same-bytes and ARM64.a64-equal all
compare **bytes**. Consider one ordinary slice helper after reconciling
length and step budgets. Do not replace CT equality with early exit.

### Ranked experiments

These are design budgets in added source lines, not measurements. Unless
noted, count tables, tests, boot and canonical rewrites separately. Stop
and reassess if a small change needs its own proof or emission pipeline.

| Priority | Approach | Budget and decision |
| --- | --- | --- |
| 1 | Shared I/O and flat one-action guards | No grammar or Direct changes. Aim for under 60 lines in Fmt. Measure review churn before migrating. |
| 2 | `cond`, then exhaustive `match` | One rule each. Target under 150 and 300 Direct lines respectively, reusing a common lowering to `if`. Preserve origin spans and recheck expanded depth. |
| 3 | Named generic function instances plus static operations | Two rules. Budget 600–1,000 lines for binding, cloning and checks, plus 150–300 for cache and audit. Compare against two handwritten instances before adding to boot. |
| 4 | Generic records and enums | No further named rules in the sketch. Budget another 500–1,000 lines across layout, constructors, ABI and boot. Wait for users of multiple instantiations of the same type. |
| Defer | Reusable `Ord`, `Hash` or `Display` concepts | Limit a first proposal to named bundles of `needs`, under 300 extra lines. Associated types and laws need separate checks. Avoid global instance search and runtime tables. |
| Defer | ML-style module parameters, e.g. `(instantiate Sorted Sort U32Order)` | Useful for a family of types and operations. Adds module identity, export substitution, private names and dependency cycles. Allow 1,200–2,000 lines for a resolver and expansion, instead of function instances. |
| Reject for now | Zig-style `comptime` types, e.g. `(Ring T capacity)` | Fits the function budget only if limited to substitution. General evaluation needs termination, memory limits, deterministic inputs and an evaluator in boot too. |

Before adopting syntax, compare each expansion against explicit Core for
output and failure behavior. Include malformed arms, bad layouts, a wrong
comparator, capture by a caller's private name, expanding recursion, a
one-step or one-word budget shortfall, secret-dependent control flow and
cache edits across modules. Run grammar parity and canonical round trips,
then measure compiler bytes, cold bootstrap, self-compile time and instance
code growth. Source-line savings alone are not an acceptance criterion.
