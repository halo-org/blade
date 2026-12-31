# Contracts and the functional prover

This is the implementation specification for the contract migration and
ProofCert v2. It defines the target language, not the set of features in the
bootstrap compiler. A contract describes a callable interface. A function
supplies its implementation. A proof explains why that implementation meets
its contract.

```blade
(module Counter
  (export maximum)
  (import)

  (contract maximum (params (x u64) (y u64)) (returns u64)
    (uses)
    (ensures (>= result x) (>= result y) (or (== result x) (== result y))))
  (fn maximum (x y) (if (< x y) y x))
  (proof maximum (cases (< x y) (then (show (>= y x))) (else (show (>= x y))))))
```

`blade prove`, `blade audit --prove` and `blade test --prove` use the same
obligations and kernel. An unchecked, unsupported or exhausted obligation is
not proved. Report the function, source location and reason. Fail proof mode
if any required obligation is not proved. Keep ordinary builds and
`build --nonfunc` independent of proof search, certificate allocation and
cache I/O for functional proofs. Neither a proof block nor a successful
functional proof replaces loan, resource, constant-time or native checks.

## Grammar

Apply this overlay to [Blade EBNF](../grammar/blade.ebnf). Replace rules
with matching names and add the new rules. Replace the entire `"(fn"`
alternative of `decl` by `function | contract | ghost`. Add `| quantifier` to
`value`. Remove the now unused `attribute` production. Keep the other rules,
including `formals`, `binding`, `params`, `method` and the local `fn` alternative
of `value`. Core omits the `vec` alternative of `type` as before.

```ebnf
module      ::= "(module" name pure? "(export" exported* ")" "(import" name* ")" items ")"
exported    ::= name | "(contract" name ")"
soft        ::= head | "(pure" | "(effect" | "(op" | "(with" | "(state" | "(arm64" | "(source"
              | "(macro" | "(rest" | "(test" | "(contract" | "(extern" | "(returns" | "(cases"
label       ::= soft | "(escape" | "(handle" | "(ct" | "(intrinsic" | "(stack-fuel"
              | "(checked-slices" | "(linear-memory" | "(arm64-linux" | "(rows" | "(Map" | "(Seq"
              | "(exists" | "(forall"

function    ::= "(fn" name binders item+ ")"
binders     ::= "(" binding* ")" | label binding* ")"
contract    ::= "(contract" name contractbody ")"
contractbody ::= formals? signature | name bounds? ct? ensures?
signature   ::= inputs returns options? nativeattr* requires? ensures?
inputs      ::= "(params" member* ")"
returns     ::= "(returns" type ")"
options     ::= ct external? uses? bounds? | external uses? bounds? ct?
              | uses bounds? ct? | bounds ct?
ct          ::= "(ct" ")"
external    ::= "(extern" name name? ")"
nativeattr  ::= "(stack-fuel" integer ")" | "(intrinsic" name ")"
ensures     ::= "(ensures" expr+ ")"
operation   ::= "(contract" name signature ")"
need        ::= "(needs" name target ")"
target      ::= head type* ")" | "(contract" signature ")"

type        ::= name | "(ref" name ")" | "(mut-ref" name ")"
              | "(array" type integer ")"
              | "(slice" type ")" | "(mut-slice" type ")" | "(vec" type integer ")"
              | "(Seq" type ")" | "(Map" type type ")"
ghost       ::= "(ghost-enum" name ghostcase+ ")"
              | "(spec-fn" name formals? inputs returns requires? decreases? expr ")"
              | "(ghost-fn" name formals? inputs requires? ensures decreases? tactic+ ")"
              | "(proof" name namedproof ")"
namedproof  ::= decreases tactic* | tactic+
ghostcase   ::= label type* ")"
quantifier  ::= "(forall" quantified ")" | "(exists" quantified ")"
quantified  ::= "(" member+ ")" expr | name expr expr expr?
tactic      ::= "(show" expr ")" | "(assert" expr ")" | "(by" name expr* ")"
              | "(unfold" name expr* ")" | "(reveal" name ")" | "(rw" name expr* ")"
              | "(cases" expr "(then" tactic+ ")" "(else" tactic+ ")" ")"
              | "(calc" expr link+ ")"
link        ::= "(==" expr tactic* ")" | "(<=" expr tactic* ")" | "(<" expr tactic* ")"
```

Keep the fused-head lexer. Quoted heads have priority over `head`. In
particular `(params` is a surface token in `inputs` only. Distinguish that
source token from the synthetic parameter group in the normalized tree.
Keep `(contract`, `(extern`, `(returns` and `(cases` available in call position.
The existing compiler and library use these spellings. A named `target` uses
an ordinary, possibly qualified head, not a reserved head. `Int` is a `name`.
The outer parentheses of a typed quantifier always enclose at least one
pair. Do not accept a naked `(x T)` as its list of binders.

A declaration has at most one `options` block. Accept `ct` first or last in this
block and print it last. Print `stack-fuel` before `intrinsic`. Reject duplicate
attributes, unknown clauses, an extra `spec` wrapper, an `abstract` marker or
a contract in a type position. Keep the existing checks on attribute values.

### Transition and prediction

Train 2 accepts the target language and old modules together. A typed
parameter and a destructuring pattern can have exactly the same tokens.
Do **not** put two `"(fn"` alternatives into the declaration table. In a
bounded pass over balanced top-level forms, collect the names of local
contracts in each module. Classify a top-level `(fn` whose name has no such
entry as an internal `(legacy-fn` token. This token has no source spelling.
Never classify a nested `fn` or an effect operation this way. Pairing uses
exact names, not declaration order. Apply the same rule to generated module
forms before checking them. Reject malformed input rather than guessing a
second parse.

For the migration table only:

1. Keep `attribute`. Append the old `decl` function alternative to `function`
   with its first token replaced by `"(legacy-fn"`.
2. Append the old `operation` alternative and add `| params type` to `target`.
3. Replace `name expr expr expr?` in `quantified` by `name expr+` to preserve
   legacy predicate forms. Only the canonical arities below have quantifier
   semantics. Reject unsupported interpretations in proof mode.

Lower legacy signatures with their original defaults. Do not infer new
permissions in old code. Migrate typed parameters, generic needs, attributes
and clauses into contracts. Give a destructured parameter a fresh name and
use field projections in clauses. Move the pattern to the body header. Move
the runtime recursion measure and proof steps to a named proof. A proof
with only a `decreases` clause is valid. Expand implicit export access modes
and write `(uses)` for an empty row. Rewrite operation declarations but keep
handler methods typed. Migrate the compiler, library, examples, fixtures,
formatting and diagnostics together. Train 3 drops the classification pass
and all three migration edits. No fallback to the old grammar remains.
An apparent type pair that parses as a pattern must actually destructure
the contract parameter. A result type in expression position is not a value.

The predictor consumes one token after classification. `contractbody` starts
with `(generic`, `(params` or a bare name. `target` starts with `head` or
`(contract`, and also a bare group open during migration. `binders` starts
with a group open or a fused label. Nullable options, attributes and clauses
have distinct starts from the following clauses and close. The optional last
expression in `quantified` is followed only by a close. The additional
`proof` declaration is distinct from the proof slot on a local function.

To check the whole table, apply the edits above to a temporary grammar and
run this from the repository root with `PYTHONPATH=test/reference`. This
uses the reference test machinery, not a compiler dependency.

```python
from pathlib import Path
import predict

rules, lexical, terms, _ = predict.read(Path("/tmp/blade-overlay.ebnf"))
table = predict.predict(rules, terms)
print(len(rules), len(terms), len(table))
```

`predict` expands postfix operators and checks every FIRST/FIRST and
FIRST/FOLLOW intersection. Expected counts against the pre-migration
productions, excluding unused internal tokens:

| Profile | Expanded rules | Terminals | Unique predictions |
| --- | ---: | ---: | ---: |
| Full | 114 | 117 | 1860 |
| Core | 114 | 116 | 1856 |
| Full migration | 116 | 118 | 2096 |
| Core migration | 116 | 117 | 2092 |

Regenerate the head lookup, token labels, prediction tables and diagnostic
sets together. Update the reference token list to admit `(params`. Keep
existing token ordinals stable where they identify normalized nodes. Check
the 8-bit continuation limit in [Parse](../compiler/syntax/parse.blade).
The overlay needs 163 states, or 174 during migration, including state zero.

## Name resolution and contracts

Collect declarations before resolving references. Use a module-local
contract table keyed by exact name, with an optional function and proof
slot on each entry. Reject duplicate slots at the second occurrence. Keep
both source spans for diagnostics. Ordinary declaration names still cannot
collide. A function may share its spelling only with its own contract and
proof. Resolve imported names through their module's export table.

- Every top-level runtime `fn` requires one local contract. There is at most
  one `proof` for that pair. A proof alone never makes a contract callable.
- A contract without a function is valid only if another contract names it
  as a base or a `needs` target, or the module explicitly exports it with
  `(export (contract Name))`. Count resolved references only. Reject unused
  declarations, self references as bases, missing bases and cycles. Report
  unmatched functions and unused contracts together to catch misspellings.
- `(export f)` exports the callable and its signature for calls. It does not
  export a reusable base. `(export (contract f))` exports only that contract
  as a base or a need. Both entries may appear once each. Reject a bare
  export of a contract with no callable, a contract export of an unknown
  contract and a call through a contract-only import. Existing type, instance
  and constant exports retain their meanings.
- Parameter names are unique, undotted and distinct from `result`. Use them
  in clauses, not destructured names. Each function binder consumes exactly
  one input in order. A simple binder repeats its input name, or uses `_`
  to discard it. Patterns must be irrefutable. Destructure accessible record
  fields in declaration order using the existing binding and loan checks.
  Reject duplicate bound names, scalar destructuring and arity mismatches.

```blade
(struct Pair (a u64) (b u64))
(contract sum (params (p Pair)) (returns u64))
(fn sum ((a b)) (+ a b))
```

A refinement `(contract f Base ...)` inherits the complete signature, names,
generic arguments, preconditions, effects, attributes and postconditions.
Resolve chains from base to leaf. A new bound may fill an absent bound or
reduce each component. A new `ct` can only add the guarantee. Conjoin new
postconditions with inherited ones. Do not allow additional preconditions,
new parameter modes, changed result types or an extern override. Check the
body against the flattened contract. A base shared by two implementations
never establishes equality of their results unless its clauses imply it.

A `requires` or `ensures` list is a conjunction in source order. A missing
list means true. Prove well-definedness before using a clause, including
bounds on reads and the preconditions of calls. Earlier conjuncts and
implication guards may justify subsequent reads. `old` takes a snapshot at
entry to the specified call, not entry to its caller. `result` is available
only in postconditions and their proofs. Reads of an updated parameter
outside `old` refer to the exit value. A write permission is not itself a
frame condition.

### Operations, generic needs and C calls

```blade
(effect Bus (contract ask (params (x u64)) (returns u64) (uses)))
(contract run
  (generic T (needs compare (StrictOrder T))
             (needs pick (contract (params (x T)) (returns T) (uses))))
  (params (a T) (b T)) (returns T))
(fn run (a b) (if (compare a b) (pick a) (pick b)))
```

An operation belongs to its effect, not the module's function table. A call
requires the corresponding effect unless handled. Each typed `op` method
must match parameter types, loan modes and result exactly and prove the
operation contract under its preconditions. Do not attach external or
native attributes to operations or inline needs. A bodyless interface that
omits `uses` has no ambient capabilities. It reads aggregates, with write
access only for explicitly mutable loans. Omitted bounds supply no budget.

Resolve `(needs op (C T ...))` by substituting type arguments for all
formals of `C` in order. An inline `contract` has no name or additional
formals. Bind `op` only in the template. Check actuals at specialization:
identical substituted types and loan modes, no extra effects, no larger
specified budgets and every required `ct` guarantee. Prove that the need's
precondition implies the actual's and that the actual's postcondition under
that precondition implies the need's. Discharge relational laws using the
implementation, not by assuming the law being checked. Reject missing or
extra arguments and circular justifications. Emit a direct specialized call.

```blade
(axiom c_stats (extern noescape no-reentry) (c-stack 8192) (c-steps 65536))
(contract accumulate
  (params (src (slice u8)) (dst (mut-ref Totals)) (seed u64)) (returns u64)
  (extern c_stats mix)
  (uses (read src) (write dst) (trust StatsApi.c_stats))
  (bounds (stack 9216) (steps 66000)))
(fn accumulate (src dst seed) (extern c_stats mix))
```

Keep the [C ABI](c-abi.md) trust checks. `extern` names a local external or
callback axiom and optionally a passed callback. Require explicit trust,
modes and bounds on the adapter even when private. Its only body expression
must match the contract's `extern` exactly. Reject an extern expression
without this clause in canonical code. The axiom is an audited trust input,
not a proof of the foreign body. No pure module may reach it.

## Inference and proof boundaries

Run these checks after typing, specialization and handler resolution, before
functional VC generation. Treat an exported instance as an export of its
specialized callable. The same rules apply to a callable named by a public
contract, so a private implementation cannot leak a private definition into
an interface. Merely exporting a contract does not publish its body.

| Missing information | Private implementation | Exported callable |
| --- | --- | --- |
| Input types, modes or result type | Error | Error |
| `uses` | Infer the least row | Error, write at least `(uses)` |
| `bounds` | Infer costs | No public budget, still measure for resource checks |
| `ct` | Infer eligibility | No guarantee |
| `ensures` | Transparent only under the test below | True, always opaque |

An inherited field counts as present. An explicit clause is a promise, not
an inference hint. Check the body and its transitive calls against that
promise, even on private functions. Never silently widen a written field.

### Access and effects

A `slice` is shared. A `mut-slice` or `mut-ref` is exclusive. A `ref` is
shared unless its parameter has an explicit write permission. Preserve
`(x (ref T))` with `(uses (write x))` and the corresponding call sites
during migration. Do not infer write permission from the body or change
these parameters to `mut-ref`.
Keep by-value aggregate reads distinct from permission to mutate storage
reachable through an aggregate. Check loan aliases and lifetime separately
from the effect row.

1. Build a row of ambient capabilities and a vector of root accesses in
   parameter order. The lattice per root is none < read < write. Seed read
   for aggregate and shared inputs and write for exclusive loans. Scalars
   passed by value need no access. Project a field, index, window, alias or
   destructured binder back to all possible parameter roots. Join reads and
   writes there. Local storage that cannot escape has no outward access.
   Reject writes through shared loans. In particular, a write annotation
   cannot make a `slice` mutable.
2. Add the capabilities required by primitive operations. Add each called
   row, mapping formal accesses to actual roots. Remove an effect only where
   a complete handler covers it. Include the handler's own outward row.
   Preserve qualified trust dependencies. Inference never authorizes a new
   trust axiom or a capability forbidden by `pure`.
3. Process the call graph from callees to callers. Within a strongly
   connected component iterate union and pointwise maximum until no entry
   changes. Use the declared row at an explicit boundary and check its body
   against that row separately. An unresolved target, unknown root or
   exhausted analysis is an error, not the empty row.
4. Validate written rows. Each aggregate or loan root occurs exactly once
   in a `read` or `write` group. Reject duplicates, unknown roots, incompatible
   modes and missing capabilities. For a read-only by-value aggregate,
   record read. An exclusive input can be borrowed exclusively even if the
   implementation never writes it. A `write` row includes read access.

### Resources and constant-time checking

Use the existing native resource accounting, not the prover's instruction
count. Compute on the specialized control-flow graph. Charge stated callee
limits where present and inferred costs otherwise. Include argument setup,
frame alignment, call overhead and cleanup paths. Stack is a peak across
live frames. Sum steps and requested heap bytes in sequence, take the
maximum across alternatives and multiply repeated work by the checked
iteration bound. Include loop headers and the exit test. Do not multiply
peak stack by a sequential iteration count. Unroll recursive costs only to
a validated stack-fuel limit. No bound on a cycle, arithmetic overflow or
unknown callee cost means unknown cost. Reject unknown or excessive costs
where a bound is required, including `--nonfunc`. A missing `heap` in a
written budget means zero. Recheck native peaks after code generation.

Infer `ct` conservatively. Start with candidate private functions. Remove a
candidate on any unsupported instruction, unknown effect, unverified call
or secret-dependent branch, memory address, loop control or indirect call
target. Iterate removals to a fixed point. Seed scalar data and loaded
contents as secret, constants and validated storage bases as public. Admit
public input facts only from checked `public` preconditions, for example
`(public (len x))`. Propagate secrecy by union through operations, aliases,
flags and control-flow joins. Validate the public inputs required at every
call site. Never infer a new public precondition. A caller may rely on an
export only if that export promises `ct`. Emit native policy and require
[TVal](../compiler/verification/tval.blade) evidence for every accepted
candidate used as constant-time. If native validation fails, withdraw the
inferred guarantee and invalidate dependent candidates. Reject a failed
explicit guarantee. This property concerns control flow and addresses on
supported targets, not measured elapsed time.

### Functional transparency

A private helper with no `ensures` is transparent if its specialized body is
loop-free, nonrecursive, deterministic and pure. Require no external write,
escaping loan, ambient effect, trust, allocation or unresolved operation.
Allow immutable reads of entry values and local computations. Require a
typed pure translation of every reachable operation. Calls use other
transparent helpers or verified pure contracts. Prove all preconditions and
safety checks before using the helper's return equation. Share one equation
per actual-argument tuple and memory version, not a textual expansion at
every occurrence. If any test fails, use the opaque contract. A written
`ensures true` also opts out of transparency.

Exports are opaque even to callers in their own module. Use only their
instantiated contracts. A caller must prove preconditions before assuming
postconditions. Verify every used implementation independently. A failed
callee invalidates the overall verification, even if its callers replay.
Never assume the current postcondition to prove itself. Reject circular
proof dependencies without checked induction.

## Ghost language and proof checking

Ghost terms have no native representation. `Int` is mathematical integer,
`(Seq T)` a finite zero-based sequence, `(Map K V)` a total immutable map and
`ghost-enum` a finite tree with named constructors. Require unique tags by
declaration order, positive recursive occurrences and at least one inhabitable
base case. Reject a recursive occurrence in a map key. A formula may snapshot
a runtime value, but runtime types, fields, branches, calls and results must
not depend on ghost data. Erase ghost declarations, clauses and proof steps
before runtime layout, symbol numbering and emission. With identical runtime
checks and optimization decisions, adding proof-only code must not change
any byte of the native image.

```blade
(ghost-enum Expr (Literal Int) (Plus Expr Expr))
(spec-fn twice (params (x Int)) (returns Int) (+ x x))
(ghost-fn twice-zero (params) (ensures (== (twice 0) 0))
  (unfold twice 0)
  (calc (twice 0) (== (+ 0 0)) (== 0)))
(ghost-fn zero-on-right (params (n Int))
  (requires (>= n 0)) (ensures (== (+ n 0) n)) (decreases n)
  (cases (== n 0)
    (then (show (== (+ n 0) n)))
    (else (by zero-on-right (- n 1)) (show (== (+ n 0) n)))))
```

- `spec-fn` defines one typed, pure expression. `ghost-fn` proves its
  postconditions, has no runtime return value and is usable as a lemma only
  after checking. Require an `Int` decrease for every recursive definition
  or lemma. Prove nonnegativity on entry and nonnegativity and strict
  decrease at each recursive call under its path condition. Do not permit
  mutual recursion without a common checked measure. Reject nonterminating
  definitions before admitting their equations.
- `(forall ((x T) (y U)) P)` nests universal binders from left to right.
  `exists` works likewise. Each binder is fresh, typed and scoped only over
  the Boolean body. `(forall i lo hi P)` means all `Int` indices in `[lo,hi)`.
  `(forall x xs P)` means all elements of the sequence, using a fresh index.
  Lower the universal restriction to implication and the existential one
  to conjunction. Empty domains give true and false respectively.
- Use mathematical sequence operations on snapshots, with checked domain
  obligations as specified by the sequence rules below. Lift machine values
  to `Int` only by an exact conversion. Keep signedness, width, truncation
  and wrap semantics of runtime expressions. Do not silently treat machine
  arithmetic as mathematical arithmetic. A map lookup, update or other
  operation without a checked defining rule remains uninterpreted.
- A named `proof` runs in the corresponding postcondition context. Prove
  steps on every applicable return path. `show` and proof-local `assert`
  create subgoals. Only proved facts may be reused. A runtime `assert` is
  still a check. No proof command establishes its own premise.
- `unfold f args...` instantiates one admissible equation. `reveal f` makes
  visible spec equations available for matching in the current proof scope.
  Neither can expose an opaque runtime body. `by lemma args...` proves the
  instantiated preconditions, then imports the proved conclusion. `rw lemma
  args...` uses a single equality conclusion from left to right on matching
  occurrences in the goal. Reject missing matches and variable capture.
- `cases p` requires Boolean `p`. Prove the same goal in both branches under
  opposite assumptions and discharge them before leaving the split. `calc`
  checks each adjacent pair in order. Nested tactics justify that link only.
  An equality chain gives equality. Ordered links give `<=` or `<` if any
  link is strict. The final result must discharge the pending goal or be
  available as a proved intermediate fact.

### Obligation generation

Build a shared SSA DAG per specialization. Name block reachability, each
assigned value and each changed storage root once. Guard branch edges with
reachability and the predicate or its negation. At a join use edge-guarded
phi equalities. Encode a store as an update of the previous memory version.
At a call, snapshot inputs, check requirements, freshen writable roots and
constrain the return and post-state by the contract. Carry unchanged roots
forward. Prove loop invariant entry and preservation separately. At the
loop header forget modified versions, assume only established invariants
and derive exit facts under the negated guard. Check decreases independently.
This makes VC construction linear in SSA nodes, edges and operand uses,
not in the number of paths. Introduce one Boolean atom per shared connective
and generate the clauses for both directions of its definition.

Use independent bounded arenas for concurrent functions. Schedule a proof
only when its required lemmas and definitions are checked. Assign obligation
ordinals in function source order, then SSA site order and clause order.
Report in that order regardless of worker completion. A resource shortage
must never cause a goal to be skipped.

## Shared prover ABI

All storage is supplied by the caller. Use flat slices of words, not pointers
between arenas. No solver or checker allocates heap storage. IDs and word
offsets start at zero. `NoID = 0xffffffff` is never a valid index. Clear
logical lengths when recycling an arena. Keep term IDs stable across theory
push and pop. Only assignments, equivalence classes, constraints, queued
consequences and reasons roll back. Do not retain references into recycled
proof buffers.

### Term pool

A `Term` occupies six consecutive `u32` words, 24 bytes. Read term `t` at
word `6*t`. `children` is a separate packed `u32` slice. Store the children
of each term in order, with no gaps, starting at the running child count
even for a leaf. Every child ID must be less than `t`. Hash-cons the entire
record except the offset, using child IDs in place of the offset. Resolve
hash collisions by exact comparison.

| Word | Field | Meaning |
| ---: | --- | --- |
| 0 | kind | Var 1, Const 2, App 3, Ctor 4, Proj 5 |
| 1 | sort | Bool 1, Int 2, other ground sorts 256 through 0x7fffffff |
| 2 | symbol | Variable ID, constant low word, operator or constructor symbol |
| 3 | childOffset | Index into `children`, not a byte address |
| 4 | arity | 0 through 8, upper 24 bits zero |
| 5 | aux | Constant high word or zero-based projection field, otherwise zero |

Encode `Seq(T)` as `0x80000000 | sort(T)` where the element sort has its
high bit clear. Reject unsupported nested sequence sorts rather than alias
sort IDs. Register opaque ground sorts and monomorphic symbols in the VC
before solving. A variable is a leaf with `symbol = t`, including a fresh
binder. Constants are leaves. For `Int` use the low and high halves of a
two's complement `i64`. Larger values need an exact expression or an
unsupported result, never truncation. Bool constants use symbols 0 and 1.
A constructor has a unique symbol of at least 256 in its result sort and its declared
argument sorts. A projection takes one child of that constructor's sort,
uses the constructor symbol and returns the selected field sort. Projection
from another variant has no reduction rule. Check the constructor and
field against the trusted type declaration, not just the recorded arity.

App symbols and signatures follow. `A` is one ground sort, `I` is Int, `B`
is Bool and `S` is `Seq(A)`. Unlisted symbols below 256 are reserved.

| Symbol | Operation | Arguments | Result |
| ---: | --- | --- | --- |
| 1 | Eq | A, A | B |
| 2, 3 | Le, Lt | I, I | B |
| 4, 5, 6 | Add, Sub, Mul | I, I | I |
| 7 | Not | B | B |
| 8, 9, 10 | And, Or, Imp | B, B | B |
| 11, 12 | Forall, Exists | Var of A, B | B |
| 32 | Len | S | I |
| 33 | At | S, I | A |
| 34 | Update | S, I, A | S |
| 35, 36 | Take, Drop | S, I | S |
| 37 | Concat | S, S | S |
| 38 | Window | S, I, I | S |
| 39 | Empty | none | S |
| 40 | Diff | S, S | I |
| 256 and up | User function | Fixed signature | Declared sort |

A literal is `(boolTermID << 1) | negative`. Complement with XOR 1. For
example term 0 is positive literal 0 and negative literal 1. A clause is an
ordered list of literals interpreted as a disjunction. The empty list is
false. Do not confuse a Boolean `Not` term with a signed literal. If both
occur, connect them through checked Boolean definitions.

### Solver and theory protocol

The shared boundary is the term pool, a trail of literals with decision
levels, and clause explanations in ProofCert form. A solver may use denser
local tables. Its adapter must map each local term, variable, premise and
step back to the shared IDs. A local ordinal or an unverified theory answer
is never evidence for the kernel.

Use this adapter interface for EUF, Simplex and sequence theory in the
integrated driver. These are logical calls on one mutable solver state, not
an additional runtime dispatch mechanism. Implement them as direct calls.
The driver owns the term pool, the proof writer and the fuel counters.

```text
push(level: u32, trailStart: u32) -> Status
pop(level: u32) -> Status
assign(literal: u32, trailIndex: u32) -> Status
check(fuel: mut-ref u64) -> Reply
explain(reason: u32, writer: mut-ref ProofWriter) -> u32

Status = Ok 0 | Unknown 1 | FuelExceeded 2
Reply[4] = [status, event, literal, reason]
event = Consistent 0 | Propagate 1 | Conflict 2
ProofWriter = steps, literals, args (mut-slice u32 each),
              nSteps, nLits, nArgs (u32 cursors)
```

`push` records the next level's start. `pop` keeps the named level and
removes all higher levels. A fresh solver starts at level zero with no
assignments. Reinitialize to remove level-zero assignments. `assign` records
one signed trail fact or ignores an irrelevant atom. A logical conflict
is an event, not a failed call. Only inspect an event on `Ok`. A propagation
names its new literal. All unused fields are `NoID`. A propagation or
conflict supplies an opaque local reason valid until the next mutation.
`explain` appends evidence ending in the justified clause and returns the
last global step ID. On failure restore the writer cursors and return
`NoID`. Each nontrivial loop in an adapter, including explanation assembly,
charges the shared fuel or a bounded solver-local sub-budget.

1. `dpll-start(s, maxDecisions, maxPropagations, maxLearned)` loads the
   ordered input clauses. Handle `Unsat` and `FuelExceeded` immediately.
   On `CheckTheory` read `dpll-size(s)`, `dpll-trail(s,i)`,
   `dpll-level(s,var)`, `dpll-depth(s)` and `dpll-common(s)`. The last
   value is the length of the prefix unchanged since the previous check.
2. Restore each theory to the checkpoint at that prefix. If a change is
   inside a level, pop the level and replay its preserved entries too.
   Push a checkpoint on entry to a level, including empty levels. Feed new
   assignments in trail order, keeping their literal IDs as reasons.
3. Send equalities and disequalities to EUF. For `Eq(x,y)` on integers,
   relate it to both `x <= y` and `y <= x` by the Boolean definition of
   equality. Never treat those inequalities as unguarded input when the
   equality is conditional. Normalize `not (x <= y)` to `y < x`. Send
   integer rows to Simplex with a row-to-premise map. Register sequence
   triggers by term ID, not by e-class representative.
4. Share equalities on common sorted terms through the same Boolean atoms.
   For a propagated literal `p` with reasons `a,b`, supply a proved clause
   `[!a,!b,p]`. For conflict use `[!a,!b]`. Withhold consequences until
   justified. A decision is never a trusted unit. If a solver only produces
   a proof under temporary assumptions, discharge them into a checked
   clause before injection or return unknown. Never copy a branch-local
   `Assume` into the global proof.
5. At each check submit one conflicting or unit explanation with
   `dpll-lemma(s,literals,rule,refs,data)`, or signal a fixed point using
   `dpll-consistent(s)`. Repeat on `CheckTheory`. Apply theory lemmas not
   yet unit as initial clauses in a bounded new run. The Boolean core uses
   watched literals, learns at the first unique implication point and
   backjumps. Log ordered RUP reasons, including the final contradiction.
6. `dpll-push(s)` returns the input count. `dpll-pop(s,count)` truncates
   inputs and drops learned and search state. This is distinct from a
   decision-level rollback. `dpll-solve` runs the pure propositional loop.
   For `Sat`, validate the candidate against every source constraint before
   reporting a counterexample. A partial theory model is unknown. For
   `Unsat`, accept only a complete certificate replayed against the VC.

### Local solver adapters

In `euf.blade` call `euf-init(nodes,edges,diseqs,levels)`, then `euf-intern`
in term order. Check the returned ID before narrowing to `u32`. Keep an ID
map if the local pool omits terms. Seal once with `euf-start`. It returns
false if already sealed. Read `euf-status` for the result. Use `euf-push`
and `euf-pop` for levels and `euf-assume(g,a,b,negative,clauseIndex)` for
trail facts. `euf-equal` is a query, not evidence. `euf-explain` and
`euf-explain-conflict` write local records
`[rule,left,right,first,count,data,negative]` and a separate ref slice.
Remap `first,count` into the global proof, intern the oriented equality for
`left,right`, and supply the positive first premise's literal as the pivot
for Resolution. Check all output IDs against the prebuilt VC pool.

EUF maps its local `AssumeEq` to an oriented positive unit `Eq(a,b)` with
an actual derivation. Use a negative literal for disequality. Resolve it
against the proved equality for a conflict.

In `simplex.blade` record the starting row before `simplex-add`. Use
`simplex-push` and `simplex-pop` to restore the row count. Keep a variable
index to term ID map. Simplex maps its dense signed
coefficients to Int terms. Record equality as two rows, strict inequality
by subtracting one from the integer upper bound, and a positive common
divisor as a tightening step. A split on `x <= k` has the complementary
branch `-x <= -k-1`. Lower leaves before parents, checking each leaf's
weights against its original rows plus the active split rows. Resolve the
complementary branch literals only after proving both branches. A rational
model alone is not an integer model.

In `seq_theory.blade` initialize `seq-open` with the term and child pools,
term count, hash slots, steps and literals. Call `seq-instantiate` with a
round limit and a step cap. Read `seq-view` for the resulting terms,
children, proofs, literals and status. Rebase the clause offsets in the
writer. Sequence rules need no refs or data.

First create `Diff` witnesses for input sequence equalities. Run one or
two rounds. Each round first processes structural facts, views and
concatenations, then reads of updates. Each stage visits new triggers in
increasing ID order up to the term count at the start of that stage.
This lets a projected read trigger an update in the same round without
feeding new reads back into their own stage. Deduplicate instances and
charge the instantiation limit before appending terms.

All modules take finite budgets. Charge before each decision, propagation,
learned clause, theory operation, instantiation or expansion. No budget
wrap, implicit retry or unlimited sentinel. A depleted counter, full arena,
unavailable explanation or arithmetic overflow ends that attempt without
a proof. The command may report `FuelExceeded` or a more specific unknown
reason.

## ProofCert v2

Use unsigned 32-bit little-endian words without padding. All offsets below
are in words relative to the named section. Do not cast a machine struct
with implicit padding to bytes. The existing `Kernel.verify` stream of
four-word `u64` records is a separate format, not a prefix of this one.

```text
Header[16] = [0x32435042, 2, nTerms, nChildren, nSteps, nLits, nArgs,
              goal, contextSHA256[8]]
Term[6]    = [kind, sort, symbol, childOffset, arity, aux]
Step[6]    = [rule, clauseOffset, clauseLength, refOffset, refCount, dataCount]
ProofCert  = Header, Term[nTerms], children[nChildren], Step[nSteps],
             literals[nLits], args[nArgs]
```

Magic bytes are `BPC2`. The total word count must be exactly
`16 + 6*nTerms + nChildren + 6*nSteps + nLits + nArgs`. Reject unaligned
byte lengths, unsupported versions, truncated or trailing data. Check every
sum and product in widened arithmetic before slicing. A step ID is its
zero-based index. At `clauseOffset` are its conclusion literals. At
`refOffset` are `refCount` earlier step IDs followed immediately by
`dataCount` rule-specific words. Pack both sections consecutively in step
order, including zero-length sections. Require both final cursors to match
the header. Reject forward and circular references, invalid signs or sorts,
wrong argument counts and every unused payload word.

### Trusted inputs and replay

```text
ProofContext {
  terms:       slice u32    packed Term words
  children:    slice u32    child IDs
  assumptions: slice u32    (offset,count) pairs into literals
  literals:    slice u32    assumption clauses in source order
  definitions: slice u32    permitted Eq(App(...),rhs) term IDs
  goal:        u32          literal or NoID
  digest:      slice u32    eight context digest words
}
check-proof(vc: ref ProofContext, words: slice u32, scratch: mut-slice u64) -> bool
```

The compiler constructs this context independently of the proof. Type-check
all symbols, signatures, binders, assumption clauses and definition
instances against the current specialization. Only allow equations of
admissible pure definitions at arguments whose preconditions are proved in
this context. Regenerate the bounded term pool deterministically before
replay. Never import assumptions, definitions, goal or a trusted digest from
a cache entry. The checker requires exact term and child equality, not
merely a matching hash.

Let `W(n)` denote four little-endian bytes and `V(xs)` denote
`W(number of words)` followed by the words in little-endian order. Compute
SHA-256 of this concatenation with no terminator or separators:

```text
ASCII("BladeProofContext2") || W(goal) || V(terms) || V(children) ||
V(assumptions) || V(literals) || V(definitions)
```

Store digest bytes in hash output order. Compare all 32 bytes and the goal
against the trusted context. Direct mode requires a last clause of exactly
`[goal]`. In refutation mode `goal = NoID`, the trusted input includes the
negated obligation and the last clause must be empty. No early success.
For example, from the single assumed literal 0, a direct proof of 0 has
one step `[1,0,1,0,0,1]`, `literals=[0]` and `args=[0]`. The last zero is
an assumption index, not a step reference.

The reference profile requires at least one step. Limits are 65,536 terms,
65,536 steps, 256 literals per clause, 1,024 refs and 2,048 data words per
step. Supply disjoint scratch of at least `3*nTerms` 64-bit words.
Check one step at a time in order. Use only previously checked results.
Overflow, inadequate space, unsupported forms or an undecidable freshness
test reject the certificate. A conservative variable-occurrence mask may
reject collisions but must never infer freshness from a possible match.

### Step rules

Names below are notation for terms, not extra wire tags. Unless stated
otherwise, references and outputs denote positive unit clauses, refs are
listed in order and data is empty. A rule with no stated premises takes
zero refs. Reject unassigned tags.

**Propositional rules**

| ID | Name | Required evidence and conclusion |
| ---: | --- | --- |
| 1 | Assume | Data `[i]`. Output exactly trusted assumption clause `i`. |
| 2 | RUP | Negate the output literals into a temporary assignment. Each ref except the last must be unit under the current assignment. Assign its sole remaining literal. The last ref must conflict. Roll back the temporary assignment. |
| 3 | Resolution | Refs `[left,right]`, data `[pivotLiteral]`. Remove the first pivot from left and first complement from right. Require both. Concatenate the remaining literals in order. |
| 4 | CaseSplit | Refs `Imp(a,g)` and `Imp(Not(a),g)` give `g`. Both implications must already be proved. |

**Equality rules**

| ID | Name | Required evidence and conclusion |
| ---: | --- | --- |
| 10 | Refl | `Eq(x,x)` |
| 11 | Sym | `Eq(x,y)` gives `Eq(y,x)` |
| 12 | Trans | `Eq(x,y)`, `Eq(y,z)` give `Eq(x,z)` |
| 13 | Cong | One oriented `Eq(ai,bi)` per child gives `Eq(f(a...),f(b...))` for matching App (except binders), Ctor or Proj with identical kind, sort, symbol, arity and projection index. |
| 14 | CtorInj | Ref `Eq(C(a...),C(b...))`, data `[i]`. Same constructor, valid index. Output `Eq(ai,bi)`. |
| 15 | CtorDisj | Equality of different constructors of the same sort gives the empty clause. |
| 16 | ProjBeta | `Eq(Proj(x,i),ai)` when `x` is `C(a...)` or one ref proves `Eq(x,C(a...))`. Match constructor, sort and field. |

**Arithmetic rules**

20, `Farkas`: take the referenced unit `Le` or `Lt` constraints followed
by the complements of the output literals, in that order. Each output
literal must be a negated constraint. Data has one nonnegative signed
64-bit integer weight, low word first, per input. Clear rational denominators
exactly before encoding. Normalize to `sum(ai*xi) <= b`. Move constants to
the right, expand Add, Sub and multiplication by a constant, and subtract
one from the bound for strict Int comparison. Use the same term ID for
identical atoms. Do not distribute products of two unknowns. Check the
weighted sum using exact, overflow-checked arithmetic, including all
negations. Require every variable coefficient to cancel and the resulting
bound to be strictly negative. This proves a clause negating the conditional
inputs, or false if all inputs were proved units. The reference checker
limits each step to 256 rows and 256 visited nodes per side.

21, `IntTighten`: one ref `Le(Mul(k,x),b)` gives `Le(x,floor(b/k))`.
Require integer constants `k > 0` and `b`, and Int expression `x`. For
example `2*x <= -1` yields `x <= -1`, not `x <= 0`. A multivariable row
may use `x = Add(y,z)`. Prove any required algebraic rearrangement first.

**Sequence rules**

All take zero refs and no data. Encode `g1,...,gn => c` as the ordered
clause `[!g1,...,!gn,c]`. Here `!` complements a literal. Use `L(s)=Len(s)`,
`R(s,j)=At(s,j)`, `I(j,n)=[Le(0,j),Lt(j,n)]` and
`N(j,n)=[Le(0,j),Le(j,n)]`. Operators `+` and `-` denote binary Add and Sub
in written order. Let `u=Update(s,i,v)`, `t=Take(s,n)`, `d=Drop(s,n)`,
`c=Concat(s,r)` and `w=Window(s,b,n)`. Let `G` be the guards
`Le(0,b),Le(0,n),Le(b+n,L(s))`.

| ID | Name | Guards in order | Consequent |
| ---: | --- | --- | --- |
| 32 | ReadSame | `I(i,L(s)), Eq(i,j)` | `Eq(R(u,j),v)` |
| 33 | ReadDiff | `I(i,L(s)), I(j,L(s)), !Eq(i,j)` | `Eq(R(u,j),R(s,j))` |
| 34 | UpdateLen | `I(i,L(s))` | `Eq(L(u),L(s))` |
| 35 | TakeAt | `N(n,L(s)), I(j,L(t))` | `Eq(R(t,j),R(s,j))` |
| 36 | TakeLen | `N(n,L(s))` | `Eq(L(t),n)` |
| 37 | DropAt | `N(n,L(s)), I(j,L(d))` | `Eq(R(d,j),R(s,n+j))` |
| 38 | DropLen | `N(n,L(s))` | `Eq(L(d),L(s)-n)` |
| 39 | ConcatLen | none | `Eq(L(c),L(s)+L(r))` |
| 40 | ConcatLeft | `I(j,L(s))` | `Eq(R(c,j),R(s,j))` |
| 41 | ConcatRight | `Le(L(s),j), Lt(j,L(c))` | `Eq(R(c,j),R(r,j-L(s)))` |
| 42 | WindowAt | `G, I(j,L(w))` | `Eq(R(w,j),R(s,b+j))` |
| 43 | WindowLen | `G` | `Eq(L(w),n)` |
| 44 | Extensionality | `!Eq(s,r), Eq(L(s),L(r))` | One of the three conclusions below |
| 45 | LenNonnegative | none | `Le(0,L(s))` |
| 46 | ConcatAssoc | none | `Eq(Concat(c,q),Concat(s,Concat(r,q)))` |
| 47 | EmptyLeft | none | `Eq(Concat(Empty,s),s)` |
| 48 | EmptyRight | none | `Eq(Concat(s,Empty),s)` |
| 49 | EmptyLen | none | `Eq(L(Empty),0)` |

For rule 44, `k=Diff(s,r)` denotes the first unequal index for unequal
sequences of equal length, zero otherwise. It is a fixed interpreted term,
not an arbitrary variable. Emit one clause per conclusion: `Le(0,k)`,
`Lt(k,L(s))` and `!Eq(R(s,k),R(r,k))`. Never omit either guard. Reduce prefix
equality to equality of valid takes. For equal-length sequences and
`0 <= lo <= hi <= L(s)`, unchanged outside `[lo,hi)` means equality of
takes at `lo` and equality of drops at `hi`.

**Explicit proof rules**

| ID | Name | Required evidence and conclusion |
| ---: | --- | --- |
| 50 | UnfoldDef | Data `[i]`. Output exactly `definitions[i]`, an admitted equation. |
| 51 | Rewrite | Refs `Eq(a,b)`, `P(a)` give `P(b)` by checked substitution. |
| 52 | CalcChain | Nonempty ordered refs of Eq, Le or Lt. Require identical adjacent endpoints, compatible sorts and the exact composed relation described above. |
| 53 | WellFoundedInd | One ref with the induction premise below, giving the universal result. |
| 54 | ForallIntro | Ref `P(x)` gives `Forall(x,P(x))`. The eigenvariable must not occur free in any undischarged assumption or depend on a restricted definition. |
| 55 | ForallElim | Ref `Forall(x,P(x))` gives `P(t)`. |
| 56 | ExistsIntro | Ref `P(t)` gives `Exists(x,P(x))`. |

For 53 use distinct fresh Int variables `m,n`. The only acceptable shape is:

```text
Forall(n, Imp(Le(0,n),
  Imp(Forall(m, Imp(And(Le(0,m),Lt(m,n)),P(m))), P(n))))
=> Forall(n, Imp(Le(0,n),P(n)))
```

Rules 51, 53, 55 and 56 use data pairs `[sourceTerm,replacementTerm,...]`
in child-before-parent order. Prefix the pairs with witness ID `t` for 55
and 56. The replacement is respectively `a -> b`, `n -> m`, `x -> t` and
`x -> t`. Always include this initial pair, even for an unused variable.
Append only changed pairs in increasing source ID order.
Validate each pair against the replacement or a reconstructed
parent with unchanged head and corresponding children. Check the complete
source and target at the root. Require all occurrences of a substituted
variable to be handled, identical sorts and fresh binders. No traversal
through an intervening quantifier or capture of a free variable. Reject an
unsupported substitution rather than trusting the proposed result.

## Functional proof cache

Use `--cache=DIR` for per-obligation replay. Reuse `Cache.sha256` and the
bounded I/O checks in [Cache](../compiler/verification/cache.blade). Keep
the existing module `.biface` and `.bproof` formats separate. This cache
stores evidence, never a trusted success bit.

```text
CacheKey, 176 bytes
  0  u8[4]   ASCII("BCK2")
  4  u32     ProofCert version = 2
  8  u32     semantic revision = 1
 12  u32     obligation ordinal within this specialization
 16  u8[32]  policyHash
 48  u8[32]  contractHash
 80  u8[32]  implementationHash
112  u8[32]  dependencyHash
144  u8[32]  contextSHA256
```

Integers use `W` encoding. `B(bytes)` means `W(byteCount)` followed by
exactly those bytes. `List(items)` means `W(itemCount)` followed by `B(item)`
for each item. Use `H(label, fields...) = SHA256(B(ASCII(label)) ||
List(fields))`. Reject unrepresentable lengths. A digest field is 32 raw
bytes, not hex. Names use exact ASCII case. Use the following canonical
input format:

- Encode a normalized syntax tree recursively. An atom is byte 0 and
  `B(spelling)`. A list is byte 1 and `List(children)`, including its head
  as the first atom. Use unsigned decimal integer spellings, decoded literal
  bytes with surrounding double quotes for strings and fully resolved
  `Module.name` spellings for global references. Preserve local names and
  declaration order. Omit whitespace, spans, paths, node IDs and compiler
  addresses. Normalize variable-length operators to their specified fold.
- A specialization identity is `List([qualifiedName, List(typeTrees),
  List(operationIdentities)])`. Use empty lists when absent. A type tree
  includes its resolved layout, declaration, invariant and type arguments.
  Encode recursive references by qualified name and include each reachable
  type declaration once in a table sorted by qualified name. Do not recurse
  indefinitely through definitions.
- `policyHash = H("policy2", target, profile, mode, List(options))`. Use
  the compiler's canonical target, language profile and arithmetic mode
  names and bytewise sorted semantic option strings including enabled CPU
  features and trust policy. Exclude scheduling, paths, logging and fuel.
  Bump the semantic revision on any change to VC meaning or rule checking.
- `contractHash = H("contract2", identity, contractTree, List(typeTable))`.
  Flatten refinements, substitute actual types and needs, expand default
  modes and use a single ordered `uses` row. Sort ambient capabilities by
  qualified name, then emit reads and writes in parameter order. Expand
  missing heap in a written bound to zero. Preserve absent public bounds
  as absent. Spell `ct` last in the options block. Preserve clause order
  and write missing preconditions and postconditions as true. The contract
  tree excludes the implementation body and proof.
- `implementationHash = H("body2", bodyTree, proofTree)` for the function
  being verified. Use a zero-length field for an absent proof. Include
  normalized implementation attributes and expanded macros. Include
  invariant and decrease expressions.
- Build a sorted set of dependency records `List([identity, kind, digest])`,
  ordered lexicographically by the encoded record bytes. `kind` is ASCII
  `contract` for an opaque call, `body` for a transparent equation, `lemma`
  for an imported theorem or `axiom` for trusted input. A contract record
  uses the callee's `contractHash`. A body record uses `H("open2",
  contractHash, implementationHash)`. Lemmas and axioms use `H("fact2",
  identity, statementTree)`. Include the closure of dependencies visible
  in an opened body or formula, visiting each identity and kind once. Stop
  at opaque contracts. `dependencyHash = H("deps2", List(records))`.

The filename is the lowercase hex SHA-256 of the 176 key bytes followed by
`.bpc2`. File bytes are `CacheKey || B(ProofCert) || SHA256(CacheKey ||
B(ProofCert))`. Check exact length, key and trailing digest before parsing.
Use a unique temporary file in the same directory and atomic rename only
after successful kernel checking. Treat a missing, stale, corrupt or
rejected entry as a miss. Run proof search for that obligation and never
return success on a cache error alone.

Changing an exported body must recheck that implementation, but not its
callers if its interface and the callers' VCs are unchanged. Changing an
exported clause invalidates its direct callers. Changing a transparent
private body invalidates every proof that opened it. Recompute the current
VC, including all admitted equations, and replay the certificate even on an
exact key match. Never use a cached proof in place of fresh resource, loan
or native checks.

## Migration examples

These excerpts show source changes, not proof receipts. The referenced
helpers, data types and predicates belong to the enclosing modules.

### Compress

Before, [Compress](../std/crypto/compress.blade) leaves exported loan
access implicit:

```blade
(fn compress-block ((input (slice u8)) (out (mut-slice u8))) BlockResult
  (bounds (stack 8608) (heap 0) (steps 258207997))
  (spec
    (requires (disjoint input out))
    (ensures
      (<= result.size (len out))
      (implies (== result.status BlockStatus.Ok) (tagged-lz77 out result.size input))
      (implies (!= result.status BlockStatus.Ok) (== result.size 0))))
  (let block (encode input out))
  (assert (<= block.size (len out)))
  (return block))
```

After, the contract names the readable and writable roots. The private
`encode` helper can omit its inferred row and budget.

```blade
(contract compress-block
  (params (input (slice u8)) (out (mut-slice u8))) (returns BlockResult)
  (uses (read input) (write out))
  (bounds (stack 8608) (heap 0) (steps 258207997))
  (requires (disjoint input out))
  (ensures
    (<= result.size (len out))
    (implies (== result.status BlockStatus.Ok) (tagged-lz77 out result.size input))
    (implies (!= result.status BlockStatus.Ok) (== result.size 0))))
(fn compress-block (input out)
  (let block (encode input out))
  (assert (<= block.size (len out)))
  (return block))
```

### Sort

Before, [Sort](../std/collections/sort.blade) compares elements directly:

```blade
(fn sorted (generic T) ((a (slice T))) bool
  (uses (read a))
  (bounds (stack 40) (heap 0) (steps 33774))
  (spec
    (requires (<= (len a) 1024))
    (ensures (unchanged a) (== result (nondecreasing a))))
  (for i 1 1024
    (invariant (<= i 1024) (>= i 1))
    (when (>= i (len a)) (return true))
    (when (> (at a (- i 1)) (at a i)) (return false)))
  (return true))
```

After, the reusable `StrictOrder` contract specifies a strict total order.
Inside the laws of a pure, total operation `self` denotes the mathematical
function implemented by the actual operation. It is not a recursive call
with the same laws available as assumptions. Prove the laws for each
actual comparator. Check `before` calls against those proved facts.

```blade
(contract StrictOrder (generic T) (params (x T) (y T)) (returns bool)
  (uses)
  (ensures
    (== result (self x y))
    (forall ((a T)) (not (self a a)))
    (forall ((a T) (b T) (c T))
      (implies (and (self a b) (self b c)) (self a c)))
    (forall ((a T) (b T)) (or (== a b) (self a b) (self b a)))))
(contract sorted (generic T (needs before (StrictOrder T)))
  (params (a (slice T))) (returns bool)
  (requires (<= (len a) 1024))
  (ensures (unchanged a)
    (== result
      (forall i 1 (len a) (not (before (at a i) (at a (- i 1))))))))
(fn sorted (a)
  (for i 1 1024
    (invariant (<= i 1024) (>= i 1))
    (when (>= i (len a)) (return true))
    (when (before (at a i) (at a (- i 1))) (return false)))
  (return true))
```

Pass the same operation through partition, sort and search. For example,
`(instance quicksort sort u32 before-u32)` supplies a verified comparator.
Require the sort contract to preserve the input permutation as well as
establish order. An always-false comparator on distinct elements fails
the last law.

### Consensus

Before, [Consensus](../std/system/consensus.blade) grants write access
through an older reference spelling:

```blade
(fn raft-restart ((r (ref Replica))) unit
  (uses (write r))
  (bounds (stack 32) (steps 54))
  (spec
    (ensures (== r.role Follower) (== r.term (old r.term)) (== r.vote (old r.vote))))
  (set! r.role 0)
  (for i 0 3
    (invariant (<= i 3))
    (set! (at r.matched i) 0))
  (return unit))
```

After migration the reference type and write permission stay the same.
The postcondition still preserves term and vote. Writing the role does
not imply preservation of either.

```blade
(contract raft-restart (params (r (ref Replica))) (returns unit)
  (uses (write r))
  (bounds (stack 32) (steps 54))
  (ensures (== r.role Follower) (== r.term (old r.term)) (== r.vote (old r.vote))))
(fn raft-restart (r)
  (set! r.role 0)
  (for i 0 3
    (invariant (<= i 3))
    (set! (at r.matched i) 0))
  (return unit))
```

### Raw DEFLATE and INFLATE

These are illustrative wrappers for the RFC 1951 example, not the tagged
block format in Compress. Before, two implementations would repeat their
signatures and clauses:

```blade
(fn deflate ((src (slice u8)) (dst (mut-slice u8))) BlockResult
  (uses (read src) (write dst))
  (spec (requires (disjoint src dst)) (ensures (<= result.size (len dst))))
  (emit-blocks src dst))
(fn inflate ((src (slice u8)) (dst (mut-slice u8))) BlockResult
  (uses (read src) (write dst))
  (spec (requires (disjoint src dst)) (ensures (<= result.size (len dst))))
  (read-blocks src dst))
```

After, both decoder implementations refine one interface. Use total pure
spec functions `valid-stream` and `reference-decode` for a complete raw
stream, `bytes` for the sequence snapshot and `seq-take` for its prefix.
Use `encoded-limit` for a proved sufficient output capacity over the
supported input range. These functions need checked definitions, not
axioms. The capacity clauses rule out an implementation that always fails.

```blade
(module Raw
  (export deflate inflate inflate-fast (contract Deflate) (contract Inflate))
  (import Compress)

  (contract Deflate
    (params (src (slice u8)) (dst (mut-slice u8))) (returns BlockResult)
    (uses (read src) (write dst))
    (requires (disjoint src dst) (<= (len src) 1048576))
    (ensures
      (<= result.size (len dst))
      (implies (>= (len dst) (encoded-limit (len src)))
        (== result.status BlockStatus.Ok))
      (implies (== result.status BlockStatus.Ok)
        (and (valid-stream (seq-take (bytes dst) result.size))
          (== (reference-decode (seq-take (bytes dst) result.size)) (bytes src))))
      (implies (!= result.status BlockStatus.Ok)
        (and (== result.status BlockStatus.NoSpace) (== result.size 0)))))

  (contract Inflate
    (params (src (slice u8)) (dst (mut-slice u8))) (returns BlockResult)
    (uses (read src) (write dst))
    (requires (disjoint src dst))
    (ensures
      (<= result.size (len dst))
      (== (== result.status BlockStatus.Malformed) (not (valid-stream (bytes src))))
      (== (== result.status BlockStatus.Ok)
        (and (valid-stream (bytes src))
          (<= (len (reference-decode (bytes src))) (len dst))))
      (implies (== result.status BlockStatus.Ok)
        (== (seq-take (bytes dst) result.size) (reference-decode (bytes src))))
      (implies (!= result.status BlockStatus.Ok) (== result.size 0))))

  (contract deflate Deflate)
  (fn deflate (src dst) (emit-blocks src dst))
  (contract inflate Inflate)
  (fn inflate (src dst) (read-blocks src dst))
  (contract inflate-fast Inflate)
  (fn inflate-fast (src dst) (read-many src dst)))
```

For a successful encode, pass exactly the written prefix to either decoder
and provide room for the original input. Validity and the reference equality
imply decoder success and equality of the decoded prefix with the input.
Nothing here promises preservation of unwritten bytes. Add an explicit
frame clause before relying on one.
