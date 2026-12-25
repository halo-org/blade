# RFC: Shorter guards and explicit transitions

**Recommendation:** change the formatter first. Keep positional constructors,
checked windows and ordinary functions. Do not add propagation, iterator or
state-machine syntax in Wave 7. Flattening 1,299 guards saves 2,598 lines
across the compiler and standard library without changing a single branch.
The most common proposed construction shortcut already works.

## Measurements

Baseline `c38d99a`, before the Wave 6 language changes. Counts include blank
lines. I walked the final body of each function as S-expressions, skipping
`invariant`, `decreases` and `by`, but including executable assertions.
`src` means the 19 top-level modules only. `std` means the 24 modules under
`src/std`. The last three rows are subsets. Each column changes just one
thing on scratch copies. Only **flat** is a whitespace-only rewrite.

| Scope | S1 | Flat | try | or-return | return-if | make | subslice | suffix |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| src | 25,114 | 22,762 | 24,916 | 24,816 | 22,496 | | | |
| std | 5,280 | 5,034 | 5,274 | 5,256 | 4,994 | | | |
| [Direct](../src/direct.blade) | 11,118 | 10,260 | 11,056 | 11,022 | 10,122 | 11,166 | 11,118 | 11,112 |
| [AeadStream](../src/std/aead_stream.blade) | 225 | 217 | 225 | 221 | 217 | 225 | 225 | 225 |
| [Csv](../src/std/csv.blade) | 214 | 192 | 214 | 208 | 182 | 230 | 214 | 214 |

The last three columns use `build/blade_rel fmt` with ordinary application
heads as layout proxies, not new type rules. Blank cells were not measured.
The guard columns try one flat line including indent and closing parentheses.
Leave the original guard intact above 88 columns. Do not add the savings.

## Early returns

Count only `(when P (body (return V)))`. This excludes an error path that
first logs, releases a resource or clears a buffer in a separate statement.

| Scope | Guards | V = false | P = (not Q) | Both, bool function | Of those, Q calls a named function | Flat fits |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| src | 1,490 | 551 | 167 | 108 | 83 | 1,176 |
| std | 160 | 30 | 14 | 4 | 4 | 123 |
| Direct | 604 | 222 | 63 | 38 | 32 | 429 |
| AeadStream | 5 | 2 | 3 | 1 | 1 | 4 |
| Csv | 18 | 0 | 3 | 0 | 0 | 11 |

Named means that the head matches a declared function name, not that the
callee's error contract matches the caller's. In [Arena](../src/arena.blade)
10 of 11 guards in `Result` functions construct an error. Only `pool-init`
returns the tested status unchanged. There are no `Result` guards in std
and no `Option` declaration in either set. The other 31 guards in enum-returning
functions are in std. None forwards a bare local.

- `(try Q)` would return false on a false boolean. Only 99 + 3 sites fit.
  Separately, `(try status Result.Ok)` would save two lines at the one
  forwarding site. Require the same nominal enum at the caller's return,
  an explicit success tag and a single evaluation. No automatic conversion
  or payload extraction. Use exhaustive `match` for payloads.
- `(or-return Q V)` replaces the negated guards. `(return-if P V)` handles
  either polarity. Evaluate the predicate once and evaluate V only on the
  return path. The latter saves just 306 more lines than flat guards across
  both directories. Neither form belongs inside an expression. An exit in a
  call argument would have to unwind partially evaluated arguments.
- For any shorthand, lower before checking. Charge the actual test, branch,
  temporaries, copies and calls. Check the caller's postcondition on every
  exit. Keep write effects, invariant obligations and CT branch checks.
  There is no implicit cleanup. In `stream-seal` the fallback is essential:

```text
(when (not (valid-size n (len frame))) (body (return (invalid-size state frame))))
```

Implement the return-only subset of the [guard layout proposal](expressiveness_rfc.md)
in [Fmt.emit](../src/fmt.blade). Use the node's flat width and pending closes,
not input whitespace. Suppress both the `when` and inner `body` breaks only
for this shape when it fits. Preserve audit layout and loop spacing. The old
formatter restored all 43 originals byte for byte. Rebuilding the 19 flat
modules produced identical stage 0, Dev and Release images. Auditing all 43
in the same order produced the same 59,095 bytes. This tests the content
of the rewrite, not an implementation of the formatter rule.

## Inline construction

`(return (CsvEvent i used CsvKind.More))` already initializes a complete
value. There are 117 + 38 executable forms headed by a declared struct name.
Eight uninitialized struct locals have immediate field stores, counting both
place spellings. Only one sets every field in declaration order. None then
returns that local. As a reverse experiment, expand just immediate constructor
returns to a fresh `var`, one `set!` per field and a return. Formatting gives
11,228 lines in Direct (22 sites), 254 in Csv (10) and 225 in AeadStream (0).
These are hypothetical longer sources, not proposed edits or proof of store
equivalence. Named `make` adds lines even over today's positional syntax.

[Direct.invoke](../src/direct.blade) and [boot](../boot/boot.lisp)
(`application`, `construct`, `init-fields`) reserve and clear the value,
evaluate arguments once from left to right and store each at its declared
offset before evaluating the next. Arity must match. Clearing padding is
not permission to omit a field. Reuse costs **zero new compiler or boot
lines**. If names become necessary, require one exact label per field in
declaration order. Reject duplicates, missing, extra and reordered labels.
Never sort effectful expressions. Resolve the concrete type first and lower
`(make Event (consumed n) (written k) (kind tag))` to `(Event n k tag)`.
Keep source positions for errors. Do not add a second aggregate ABI.

A scratch `sample(n u64, k u64, tag u8)` returned that 24-byte event
(offsets 0, 8, 16, alignment 8). The same driver called it with 8, 5, 2 and
checked each field. Both versions ran under boot and both native modes.

| Body | Direct code bytes | Steps | Direct stack | Boot stack | Boot ELF bytes |
| --- | ---: | ---: | ---: | ---: | ---: |
| Local, three stores, return | 95 | 15 | 48 | 48 | 396 |
| Inline return | 72 | 6 | 48 | 48 | 384 |

Direct bytes span the first two function starts in `BLADETV1`. Steps and
stack are minimum accepted budgets using `--nonfunc` and `verify`, identical
in Dev and Release. Boot bytes include the driver. Boot stack comes from
`check_contracts --list` with the exported helper appended to the compiler.
This measures a single helper, not a speedup guarantee.

Both compilers rejected two or four arguments. Adding the invariant
`(inv (<= self.written self.consumed))` made Direct reject `(Event 2 5 2)`
under `--nonfunc` (exit 6), while boot accepted it.
Boot is not a proof checker. With `--invariants` or
`--nonfunc`, Direct checks the completed constructor, including on a proof
cache hit. Zero initialization and individual writes instead have their own
[obligations](architecture.md#struct-invariants). Do not erase those checks
by folding arbitrary stores. Do not infer support for nested checked values
from support for ordinary struct payloads.

## Windows and loops

Of 98 + 27 `window` calls, 18 + 4 spell `(window s lo (- hi lo))` with
the same atomic `lo`. In 9 + 2 of those, `hi` is `(len s)`. Direct has nine
range sites including four tails. Neither library example has a range site.
A repeated expression for `s` need not be pure. These counts are not a safe
rewrite rule.

Direct and boot already check the start against the length and the count
against the remainder before scaling by element width. For an exclusive
upper endpoint, use a helper. This one passed Dev and Release `--nonfunc`
and `verify` at the shown minimum budgets. It also ran under boot for
`[1,3)` and the empty `[4,4)` on a four-byte input.

```text
(fn sub-u8 (params (s (slice u8)) (lo u64) (hi u64)) (slice u8)
  (uses (read s))
  (bounds (stack 56) (steps 17))
  (spec
    (requires (<= lo hi) (<= hi (len s)))
    (ensures (== (len result) (- hi lo))))

  (body
    (assert (and (<= lo hi) (<= hi (len s))))
    (return (window s lo (- hi lo)))))
```

The assertion guards subtraction. A spec alone is not a runtime check.
If call cost justifies a builtin, evaluate `s`, `lo`, `hi` once in that order.
Use unsigned indices, trap unless `lo <= hi <= len(s)`, and keep the length
fact `hi - lo`. `suffix` uses the captured length. Preserve the storage owner,
mutability, disjointness requirements and lifetime. No allocation, extent
widening or conversion to writable storage. Require public address and trap
inputs in CT code. Use a generic helper first when concrete instances allow.

Of 334 + 142 `for` loops, 31 + 0 run from zero to `(len xs)`. Only four
start their body with `(let x (at xs i))`, none in the three measured files.
`(for-each i x xs …)` would save at most that binding per loop. Restrict `xs`
to a stable local. Lower to this exact indexed loop with its invariant and
decreases clause, binding a read-only copy after the bounds check. Reject
escaping references and aliasing writes. Count the copy and the index.
The baseline strict cost model requires literal `for` limits. It must still
reject an unbounded length (53). Use a literal cap with an explicit length
guard as in `Csv.fragment` rather than disguising this limit.

## Transitions are functions

Use the explicit event/action split from the Wave 6 sans-IO design.
One bounded step accepts an event and caller-owned buffers. Return a state
and an action, or mutate a caller's state and return the action with exact
progress counts. Put I/O, clocks and polling in the driver. Audit transitive
effects, not just the absence of `linux` or `trust` on the step's header.
A driver can replay the same events, including partial writes, cancellation
and timeout. No hidden queue, suspended stack or borrowed view surviving
buffer reuse.

With rich payloads, match an event once and construct a result in each arm.
For example, `(return (Transition next action))` can pair an explicit state
with a `WantRead`, `WantWrite`, `WantTimer`, `Ready` or `Closed` action.
Budget the concrete largest payload, padding, temporary copies and result
slot. The baseline's fixed 16-byte union and single `u64` payload are not
evidence for rich payload costs. Do not branch on secret state. AeadStream
keeps its mode and final flag as data, not event dispatch keys.

As a separate check I built the rich-enum prototype at `b18f189`. Its
`test/blade/rich_protocol.blade` needs no new keyword for `(return (Idle))`,
`(return (Waiting (payload event Begin)))` or a `Reply` carrying a window.
The 39-line module audited to 406 bytes with one exported function and no
trust entries. With its `rich_enums.blade` driver the boot image ran, and
`Wire.step` passed `--nonfunc`, `verify` and execution with minimum budgets
of 152 stack bytes and 55 steps in both native modes. These are lower than
the declared 512 and 256. A scratch `match event` with `Cancel`, `Begin header`
and `Data bytes` arms and a final `(return state)` also took 39 lines and
parsed in the combined grammar below. It buys explicit coverage, not fewer
lines. This last layout was not compiled.

The async RFC considers per-state event handlers. Here the alternative is
a smaller `machine` declaration with ordered `(edge P V)` rules and
a mandatory `(otherwise V)`. Lower it to a function with one returning guard
per edge followed by the fallback. Evaluate only the first selected value.
Keep all headers, including bounds. There is no implicit loop or state.
In `Csv.advance` the CR test precedes validation and quoted text precedes
delimiter handling. These are overlapping predicates, not disjoint variants.

| Layout for advance alone | Function lines | Whole Csv lines |
| --- | ---: | ---: |
| Current | 26 | 214 |
| Flat guards | 18 | 206 |
| cond with returning arms | 18 | 206 |
| machine | 11 | 199 |

Keep an arm flat through column 88, otherwise break before its value or
body, then inside the body if needed. Both scratch forms expanded back to
the exact original via returning guards and `fmt`. Audit stayed at 9 lines,
1,286 bytes, three exported functions and no trust entries. The private
function is not in that interface. Release `build --nonfunc` with
`test/blade/std_csv.blade` produced identical 9,827-byte verified executables
that ran successfully. The original `advance` budgets remain 40 stack bytes,
zero heap and 89 steps. These are expansion results, not measurements of
an implemented `machine` or a rich enum backend. Saving seven lines over
flat guards buys no exhaustiveness check or audit improvement. Reject it.

## Grammar experiment

Add these alternatives to `expr`, `stmt` and `decl`, not replacements for
the existing alternatives. Test `init` and `edge` as new rules.

```ebnf
expr  ::= "(make" name init+ ")" | "(subslice" expr expr expr ")" | "(suffix" expr expr ")"
init  ::= head expr ")"
stmt  ::= "(try" expr name? ")" | "(or-return" expr expr ")" | "(return-if" expr expr ")"
        | "(for-each" name name name loop ")"
decl  ::= "(machine" name params type meta? uses? bounds spec? proof? edge+ "(otherwise" expr ")" ")"
edge  ::= "(edge" expr expr ")"
```

I ran [predict.Grammar](../test/predict.py) and `machine()` on scratch
copies of both EBNFs. **Zero LL(1) conflicts** in every row. Rules include
lexical rules. Count distinct table columns and their nonzero actions. Core
has one fewer token than S1 and identical remaining counts. Wave 6 here
means the [earlier RFC grammar](expressiveness_rfc.md#smallest-useful-language-changes)
with `expr` as the match subject, optional formals on functions, structs and
enums, and unified `instance`. This is a composition test, not a release claim.

| Change vs baseline | Rules | S1 tokens | States × columns | Edges |
| --- | ---: | ---: | ---: | ---: |
| None | 33 | 73 | 71 × 50 | 242 |
| make | 34 | 74 | 74 × 51 | 257 |
| Three guard forms | 33 | 76 | 73 × 52 | 255 |
| Both slice forms | 33 | 75 | 71 × 51 | 253 |
| for-each | 33 | 74 | 74 × 51 | 246 |
| machine | 34 | 76 | 81 × 53 | 265 |
| All candidates | 35 | 83 | 89 × 58 | 310 |
| Wave 6 only | 37 | 80 | 88 × 57 | 284 |
| Wave 6 plus all | 39 | 90 | 106 × 65 | 354 |

Use wide row offsets above 255 edges. Recompute the parser stack for 6,890
`u32` actions in the last row. A literal fused head wins over `head`.
The combined grammar rejects four baseline files: `(suffix` parameters in
Cache and Bytes, an `(edge` field in Check and a `(match` parameter in
Compress. Even the earlier RFC's slot function collides on heap/suffix,
proof/return-if and requires/try. Prefer ordinary library names. A new
reserved head needs a compatibility scan, regenerated slots and tables,
stable existing token IDs and fresh native and boot acceptance tests.

## Ranked Wave 7 plan

These are review caps on **added source lines**, not measured implementation
sizes. Count canonical compiler lines including grammar tables, excluding
cache, tests and the mechanical reformat. Count cache and boot separately.
Stop at the cap for review rather than weaken a check.

| Rank | Decision | Compiler | boot.lisp | Cache |
| --- | --- | ---: | ---: | ---: |
| 1 | Flat single-return guards in Fmt | 48 | 0 | 0 |
| 2 | Document positional returns and test explicit transitions | 0 | 0 | 0 |
| 3 | Trial a library range helper with checked endpoints | 0 | 0 | 0 |
| 4 | Only if profiles justify a range builtin instead | 160 | 24 | 16 |
| 5 | Defer propagation, named construction, iteration and machine | 0 | 0 | 0 |

For rank 1 require 87/88/89-column fixtures, nested closes, idempotence,
round trips, unchanged audit and bootstrap fixed points. Separate the
repository reformat from semantic edits. Rank 4 requires endpoint and alias
negatives, CT and exact-cost controls, Dev/Release verification and boot
parity. The other ranks require no grammar changes.

For any future form keep S1 comment-free. Print one spelling per surface
AST without consulting the environment. Preserve source origins through
lowering and run the same checks on the resulting Core, including on cache
hits. Bind cached proofs to the lowering version, concrete layouts, effects,
contracts and dependency digests. Invalidate incompatible entries and replay
certificates against regenerated obligations. Whitespace alone must not
change the meaning of a cached proof.
