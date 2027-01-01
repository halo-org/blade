# Type qualities, checked construction and resource bounds

This is the implementation contract for the language extensions. It describes
what a compiler accepting these forms must check, not the feature set of every
bootstrap stage. A frontend may recognize a form before its checks exist. In
that case it must reject compilation, not discard the form.

## Syntax and representation

Apply these changes to [Full](../grammar/blade.ebnf) and
[Core](../grammar/blade_core.ebnf). Keep the other productions, including
`when`, `for` and `while`. Replace just the `type`, `enum` and `instance`
alternatives of `decl` with these right-hand sides:

```ebnf
"(type" name alias ")"
"(enum" name variables? flag* plain variant+ ")"
"(instance" name name extent+ ")"
```

Replace or add these productions. Omit the `vec` alternative in Core.

```ebnf
record    ::= layout | inv member+ | variables genericbody | entry+ layout?
layout    ::= "(layout" integer integer ")" inv? field+
genericbody ::= inv member+ | entry+
entry     ::= label content? ")" | invariant
content   ::= type name*
flag      ::= head name* ")"
variables ::= "(generic" formal+ ")"
formal    ::= name | head constraint ")"
constraint ::= name | head name+ ")"
formals   ::= "(generic" formal+ need* ")"

alias     ::= plain | head wrapped ")"
wrapped   ::= plain | head expr ")"
type      ::= plain | head type ")"
plain     ::= name | "(ref" name ")" | "(mut-ref" name ")"
            | "(array" type extent ")"
            | "(slice" type ")" | "(mut-slice" type ")" | "(vec" type integer ")"
            | "(Seq" type ")" | "(Map" type type ")"

extent    ::= integer | name | "(+" extent extent+ ")" | "(*" extent extent+ ")"
            | "(-" extent extent ")"
poly      ::= integer | name | "(len" name ")" | "(+" poly poly+ ")" | "(*" poly poly+ ")"
bounds    ::= "(bounds" stack? heap? "(steps" poly ")" ")"
stack     ::= "(stack" integer ")"
```

Use the existing fused head tokens. The parser consumes one `label` before
choosing between a marker and field content. It consumes one `head` before
choosing `plain` or a nested head in `wrapped`. No choice needs a type lookup.
Check these contextual restrictions before lowering:

- After `open-record` and `generic`, when present, a struct takes zero or more
  markers, at most one `invariant`, then either nonempty inferred fields or
  `layout` and offset fields. Enums take markers between `generic` and the
  integer tag type. A marker is `(no-copy)`, `(linear)`, `(secret)`, `(local)`
  or `(sealed)`. A list starting with `sealed` may also list the other four
  names, so `(sealed linear secret)` means `(sealed) (linear) (secret)`.
  Give this spelling precedence over a field named `sealed` whose type
  would be a quality name.
  Reject duplicates, unknown markers, misplaced markers and `sealed` with
  `open-record`. Legacy `inv` keeps its old position and cannot accompany
  `invariant`.
- A struct template may also use `(owns T)` once per type formal in the
  marker prefix. Reserve that shape there. Other inferred fields require
  exactly one type. In particular `(sealed bool)`, `(local u64)` and
  `(secret (slice u8))` are fields, not markers. A parameter is still a
  `member`, never a marker.
- A `formal` is `T`, `(T (allow linear secret local))` with any nonempty
  subset of the four quality names, or `(N u64)`. Reject duplicate names
  and unknown constraints. The only type wrapper with an ordinary head is
  `(secret T)`. In a type declaration the additional nested-head form is
  `(Base (where predicate))`. Reject redundant nested secret wrappers.
- `never` is a `name`. `declassify`, the arithmetic and wipe operations, and
  map operations use ordinary call syntax. Check their arity and types, not
  just the token spelling.

Keep all token IDs and the five `u32` words of `Parse.Node`. In particular
`Tok.Head = 69`, `Tok.Name = 71`, `Tok.Inv = 72`, `Tok.Invariant = 35` and
`BadToken = 124`. Keep `flat` for formatting, binding and lowering flags,
including `OpenRecordName = 0x08000000`. Store declaration modifiers, owned
formals, nominal refinements and value qualities in separate bounded tables
keyed by declaration or expression ID. Remap them when cloning nodes. Do not
pack them into Direct's element, shape or length bits.

Extract the marker prefix before layout planning. Lower a struct invariant
to `Tok.Inv` in the existing invariant slot. Keep `Tok.Invariant` on loops.
Keep `Tok.Generic` at the template's second child. Walk children via `end`,
not a fixed stride, until formals, extents and missing bounds are resolved.
Retain source spans for diagnostics. The formatter must round-trip both
profiles. Stage 1 must still compile every compiler module with `boot.lisp`.
Use only bootstrap-supported forms there, including ordinary conditionals
rather than executable `select`.

## Qualities and ownership

A concrete type has a monotone `u16` mask. Unassigned bits are zero.

| Bit | Mask | Meaning |
| --- | --- | --- |
| 0 | `0x01` | `no-copy`. Moving invalidates the source. |
| 1 | `0x02` | Must consume. `linear` sets bits 0 and 1 (`0x03`). |
| 2 | `0x04` | `secret`. Dataflow restrictions apply. |
| 3 | `0x08` | `local`. Cannot cross a thread boundary. |
| 4 | `0x10` | Cannot reinterpret as bytes. Internal only, no source spelling. |
| 5 | `0x20` | Ghost. Erased and unavailable to runtime code. |

Start with the declared bits. After substitution OR in the masks of stored
fields, array elements, every possible enum payload and every `owns` argument.
Compute the least fixed point. Reject impossible recursive layouts. A formal
mentioned only in a template header contributes nothing. An `Id` storing only
a `u64` stays plain even for a key argument. An `Option` or `Result` storing
that key inherits its restrictions even before the variant is known. `owns`
adds no field or runtime bytes. Ghost-only fields do not enter runtime layout.

An exported plain formal admits arguments with `(mask & 0x0f) == 0`.
An exported `Id` must opt in to a key argument even if it stores no key.
`allow` grants exactly the listed bits, including both bits for `linear`.
These are permissions, not properties assumed of every argument. Infer the
requirements of private templates by checking each specialization. Recheck
bodies, permissions and results after substitution. An allowed linear argument
still cannot be copied. Ghost types require a ghost context.

- Track moves by place. Transfer outstanding loans and their original lifetimes
  with the value. A read loan or exclusive loan never consumes its referent.
  Track `secret` and `local` through loans without making a loan responsible
  for consuming its referent. Reject dynamic slices of must-consume elements.
- On every reachable edge a linear value is live, assigned to one pending
  cleanup, or consumed. Transfer by value to a checked owner, return it, or
  destructure it in its defining module and account for every linear part.
  Reject live drops, discards, overwrites, partial moves without tracked
  ownership, incompatible joins and inconsistent loop back edges. Check
  early returns and escaping effects too. There is no implicit destructor.
- After migration `ref` means shared read only. A write permission cannot
  upgrade it. Require `mut-ref` or `mut-slice` for writes. Prove disjointness
  for sibling fields or windows. Overlap with the whole object still conflicts.
  `window` preserves origin, range and permissions on arrays, slices and their
  loans. `ref-window` is only a migration alias. Reject `local` values, loans
  and captures at task and parallel thread boundaries. Shared mutation requires
  explicit synchronization.
- `view-as` checks both element types, alignment and extent. Only integer
  primitives and gap-free records and arrays of such integers qualify. Set
  bit 4 for all other layouts, padding, bools, enums, loans, descriptors,
  ghost types, sealed or invariant types and restricted ownership or data.
  Propagate that bit through storage and aliases. An integer representation
  alone is not permission to reinterpret a value.

## Valid values

```blade
(module Values (export Port Replica) (import)
  (type Port (u16 (where (and (>= it 1) (<= it 65535)))))
  (struct Replica (sealed)
    (invariant (<= self.commit self.term))
    (commit u64) (term u64)))
```

`sealed` restricts construction, field access, mutation and destructuring to
the defining module, including through aliases. This also covers selecting
and matching sealed enum variants. A client may pass, borrow and return the
whole value. Ordinary opaque records keep their existing access rules.
`invariant` requires a sealed struct and conjoins its nonempty list of
pure Boolean expressions on `self`. `where` introduces a distinct scalar with
the layout and ABI of its native integer base. Its pure Boolean predicate
binds `it` to the base value. Resolve names, sorts and definedness at the
declaration. Never assume the predicate to prove itself.

Prove validity on construction, including zero initialization, conversion
from the base, assignment, and update through a mutable loan. For example
`(Port x)` needs evidence for the predicate at `x`. Reject an unproved
obligation with `E006`. Do not insert a hidden runtime test. Widen a valid
scalar to its base by value or through a strictly read-only view. Arithmetic
produces the base type. Never widen writable storage, including
`(mut-ref Port)` to `(mut-ref u16)` or a mutable slice of ports to one of
integers. Representation equality is not type equality.

DirectProof, VcgenLower and bounds-check elimination must use the same
substitution of `self` or `it` at entry, projections, valid indexed reads and
checked call results. Prove the index valid **before** assuming anything about
the element. Invalidate facts on a possible write, including through calls.
Reestablish the invariant after updates and before any observation, borrow,
return or effect exit. Never export an unchecked mutable view of a field that
could invalidate its parent. An invariant may justify a nonzero divisor or
index bound. It does not waive any other arithmetic or memory check.

## Array extents and specialization

```blade
(module Blocks (export Block32) (import)
  (const KeyLen u64 32)
  (struct Block (generic (N u64)) (bytes (array u8 N)))
  (instance Block32 Block KeyLen))
```

Resolve `extent` in the declaration's scope using visible local or imported
`const u64` values and size formals, never runtime bindings. Check constant
arithmetic as `u64` without wrap. Reject unresolved names, cycles, underflow,
overflow and lengths outside `1..65536`. Also check layout products and frame
limits. Apply this rule in every type position, including contract and ghost
signatures. `(array u8 (* 2 KeyLen))` here means exactly 64 elements.

An `instance` supplies arguments in formal order, followed by required
operations. Only size positions accept integer literals or arithmetic.
At inferred calls bind a bare size formal from a concrete array length.
Repeated bindings must agree. Evaluate compound extents once their operands
are bound. Do not solve backwards for missing sizes. Require an explicit
instance if inference is incomplete. Substitute in types, bodies, contracts
and budgets before layout or verification. Key specializations by template,
concrete type identities and qualities, evaluated sizes and operation
identities. Reuse equal keys. No runtime size argument or heap allocation
is introduced.

## Effects, results and cleanup

`never` is the existing `Primitive.Never` (14), not `unit`. It has no value
or result slot. Reject reachable fallthrough and any path returning a value
from a `never` function or operation. A nonreturning call satisfies any
expected result type. Ignore it when joining continuing arms of `if`, `cond`,
`match`, `try` and `handle`. If no arm continues the result is `never`.
Still check effects, termination and costs on nonreturning paths.

A method that returns normally resumes its operation with the operation's
result type. `(escape x)` instead supplies the enclosing handle's result.
Check that type against all normal body results and all escapes to that
handle. It may be a record or enum. Use Direct's ordinary caller-owned
aggregate slot for normal returns. Give each aggregate-valued handle its own
answer slot in the receiving frame. Write the full value, including tag and
payload, before unwinding. Propagate the existing escape tag separately.
Never return a pointer to a discarded frame or let a loan of handler state
escape. Transfer linear ownership once, even across the hidden slot.

Extend the [cleanup rules](ergonomics.md) to every call that can transfer
control to an enclosing handler. Evaluate the outgoing value once. Run reached
cleanups once each, newest first in every exited scope, from innermost scope
through skipped call frames. Stop at the receiving handle before continuing
its caller. Do not unwind the protected computation on a resuming operation
or while a task is suspended. Clean up the method's own scope when it exits.
Normal completion, failed `try`, `or-else` exits, `return` and each loop
iteration use the same exited-scope rule. This is not trap recovery.

A consuming `defer` reserves the owner when reached. For example, after
`(defer (wipe-key k))` a shorter read loan may end before cleanup, but a move,
overwrite, second consuming cleanup or loan surviving cleanup is invalid.
Check the cleanup with the bindings visible at declaration and the values at
exit. Preserve handler evidence and the pending result across cleanup calls.
Effects, including asynchronous operations, need an enclosing handler and
appropriate `uses`. Reject unhandled effects and exits from cleanup that could
skip a pending obligation. Charge cleanup calls, suspension state, live frame
peaks and steps on every applicable path, without double charging a shared
exit. No hidden release code runs outside the checked control flow.

## Resource contracts

An export without `bounds` publishes its derived peak stack and derived step
bound and promises zero heap bytes. An omitted `stack` inside `bounds` also
means derive. An omitted `heap` always means zero on exports and in written
budgets. A private body with no budget retains inference. Declarations with
no body to analyze require explicit limits or a checked inherited contract.
An explicit limit is a ceiling. Check the implementation against it and use
the ceiling for calls, so changes beneath it do not change the public cost.
Stack is peak live bytes along a call chain. Heap is total bytes requested.

For example `(bounds (steps (+ 64 (* 16 (len xs)))))` derives stack and
allows at most `64 + 16·len(xs)` steps. Sizes refer to entry values of
unsigned scalar parameters or lengths of slice parameters. Fold fixed array
lengths and constants. Bounds describe mathematical work, not machine
arithmetic on user data.

Use a flat polynomial with eight slots **including** the constant. Each slot
holds `coefficient: u64`, `a: u32`, `b: u32`. For zero-based parameter `i`,
use variable ID `2*i+1` for its value and `2*i+2` for its length. Zero means
no factor. Normalize constants to `(0,0)`, linear terms to `(a,0)` and
quadratics to `(a,b)` with `0 < a <= b`. Sort by degree then IDs. Combine
like terms, drop zero coefficients and zero-fill unused slots. No heap or
pointer links. Keep unknown distinct from the zero polynomial.

- Add sequential costs. For alternatives use a coefficient-wise maximum
  after accounting for the guard. Multiply a loop's per-iteration bound by
  a proved trip bound. Include entry work and the final guard. At calls
  substitute argument bounds, then normalize. `8 + 4·len(s)` costs at most
  72 for a window of length 16 and `8 + 4·n` for a window of length `n`.
- A half-open `for` from zero to `n` has at most `n` iterations. For a
  `decreases` measure prove a nonnegative entry bound and strict descent on
  every continuing edge without wrap. If zero can execute a final iteration,
  include that iteration. A positive unsigned `w`-bit rank at least halved
  toward zero on each back edge gives at most `w` positive iterations.
  A syntactic measure alone is not a proof. Retain recursion and stack checks.
- Accept a symbolic ceiling if each derived coefficient is at most the
  corresponding declared coefficient, treating absent terms as zero. This
  is sufficient, not complete. A proved finite upper bound may first replace
  a variable in the **derived** cost. Never use a sample input, overflow or
  truncation as evidence. Reject unknown costs, degree above two, more than
  eight normalized terms, coefficient overflow and unrepresentable concrete
  totals. No external solver is needed.

Publish the effective stack, heap and normalized steps in both `audit` and
`.biface`. Bind exported qualities, generic permissions, invariant predicates,
concrete sizes, relevant type identities and cost summaries into the interface
digest before reusing dependent proofs. Encode numbers little-endian, with
stack and heap as `u64` followed by the eight slots in field order. Do not
serialize host padding or local node IDs. Version the interface when adding
these fields. A prior interface lacking them cannot authorize a cache hit.

## Secret data and native arithmetic

A public value may flow to `(secret T)`, not the reverse. Join taint across
operators, conversions, calls, aggregates, projections and memory. A secret
condition taints the result of branchless `select`, as does either input.
Reject secret control flow, including short-circuit tests, matching, implicit
checks and loop bounds. Reject secret addresses or indices, shift counts,
division or remainder operands, public stores, output and system calls.
A public slice length is not made secret just because its elements are secret.

`(declassify x)` explicitly releases the selected value's data taint. For
`x: (secret T)` the result is `T`. This removes only the outer secret bit,
not restrictions intrinsic to `T`. It grants no private access, changes no
alias or ownership and cannot justify an earlier secret-dependent operation.
Release a computed value, not a writable view of secret storage. Record each
release in its contract summary and audit with source span and result type.

The following calls use unsigned `u64` operands. Both built-in result records
have two `u64` fields at offsets 0 and 8, size 16 and alignment 8. Use ordinary
record projections and aggregate returns. Both words inherit input taint.
Let `B = 2^64` and prove that input `c` is zero or one.

| Call | Result fields in order | Exact relation |
| --- | --- | --- |
| `(mul-wide a b)` | `WideProduct.lo`, `hi` | `lo + B·hi = a·b` |
| `(adc a b c)` | `CarryResult.val`, `carry` | `val + B·carry = a+b+c` |
| `(sbb a b c)` | `CarryResult.val`, `carry` | `val - B·carry = a-b-c` |

The output carry or borrow is always zero or one. On x86-64 emit unsigned
`MUL`, `ADC` and `SBB` respectively. Set and capture the carry flag without
secret-dependent jumps. No additional integer widths are exposed.

`(zeroize buf)` and `(wipe-bytes buf)` are the same `unit`-returning write
on an exclusive mutable byte slice or writable byte array, including secret
bytes. Require write permission and a public extent. Overwrite exactly those
bytes with zero, including a no-op on an empty slice. Preserve the stores as
observable barriers through optimization and instruction selection. Charge
the full work. This does not promise erasure of other copies or registers.

Seed TVal from secret parameters, memory and local definitions, even without
an explicit `ct`. Retain existing `ct` checks. Track taint through registers,
flags, spills, calls and both result words. Validate the native instruction
forms, carry chain, release sites and wipe coverage against the expected
operations. Reject unknown forms or missing stores. Test edge cases against
exact arithmetic and inspect optimized code in addition to `blade verify`.
These checks enforce the machine-code policy, not elapsed time.

## Proof rules

A ghost `(Map K V)` is immutable. `(map-empty)` requires an expected map
sort. `(map-get m k)` is total, with an unspecified but deterministic value
for an absent key in a given map. `(map-contains m k)` is false on the empty
map. For `p = (map-put m k v)`, a read at `k` yields `v` and membership is
true. At a provably different key both observations equal those of `m`.
Otherwise split on key equality or leave the goal open. Apply the same rule
at each update in a chain. Distinct maps of the same sort require a witness
key where membership **or** value differs, even for absent keys. Never assume
that absence implies a particular value.

For equal-width unsigned `x,y`, `(& x y)` is at most either input and
`(| x y)` is at least either input. For a representable positive power of two
`m`, `(& x (- m 1))` equals `(% x m)`. For positive `m`, the unsigned
remainder lies in `[0,m)`. Apply this to the actual typed dividend, including
`(+ a b)`. Replacing a machine sum with a mathematical sum requires separate
no-overflow evidence. Do not generalize these rules to signed or mixed sorts.

Lower typed terms through VcgenSsa and SmtCore. Require ProofKernel v2 to
replay the argument sorts, witnesses, key equalities or disequalities, widths
and side conditions for each step. Reject invalid certificates. Exhausting a
fixed-capacity arena or failing a side condition never proves a goal.

## Frontend verification

Apply the grammar changes in a scratch copy. Run `predict.Grammar`,
`machine()` and `check_predictions` from
[test/reference/predict.py](../test/reference/predict.py) on both profiles.
The delta above yields 84 productions and 193 states in each, with zero
LL(1) conflicts. Full has 124 token columns before compression, 99 distinct
columns and 2530 edges. The continuations `ItemTail` and `Parameters` are
44 and 102. Regenerate the tables, including placement, and check the Full
actions with the
[native table checker](../test/blade/compiler/check_grammar_table.blade).

For a compact predictor, keep logical column IDs in the grammar tables and
order physical columns by increasing number of nonzero actions, breaking
ties by logical ID. Apply that permutation to both edge and token columns
before dense-row-first placement. This fits 3344 action slots. For lowercase
hex table digits `c`, `(((c >> 6) * 9) + c) & 15` decodes a nibble within
the existing predictor budget. Verify both positive and malformed forms in
Stage 1, Dev and Release and check that old fields named `sealed`, `linear`,
`local` and `secret` remain fields.
