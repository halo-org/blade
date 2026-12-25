# RFC: Bounded async I/O without suspended stacks

**Use an ordinary function for the protocol and an explicit reactor for
I/O.** One call consumes one event and returns the next state and one
request. The caller supplies the storage. Start with level-triggered epoll on
Linux and the same protocol under deterministic simulation. Prefer rich
events and exhaustive `match` to a new state machine language. Prioritize
enforcing the effect boundary over shortening the dispatch code.

This is a design, not a new compiler guarantee. Measurements use `c38d99a`
unless a prototype revision is named. No compiler, boot or runtime changes
are required to write the explicit version.

## One framed RPC, one tick at a time

Echo one binary request with a one-byte public length from 1 to 63. Wait
for a pacing timer before returning the frame, including its length. This
is the wire format of the Frames prototype (`f84b9da`), restricted to one
request with an added timer. It does not accept a second pipelined frame.

Start with `(Step Phase.Head Action.WantRead 0 1)`. For `WantRead`, fill
only `b[pos:end]`. For `WantWrite`, send only that range. Report the
actual positive count as `Bytes` or `Sent`. Check it **before narrowing**
to `u8`. Retain the request on would-block. Report EOF, timeout or an I/O
error as `Fail`. Deliver `Timer` once the requested delay expires. The
caller handles `Ready` once and then closes. `Close` never requests more
work. The caller never edits the state or overwrites a pending reply.

This complete S1 example uses compact line breaks. Only `header` reads a
byte. The payload stays in place. The second comparison in `advance` gives
the invariant checker a direct bound on the computed cursor.

```blade
(module Echo
  (export main tick)
  (import)

  (enum Event u8
    (Bytes 0)
    (Sent 1)
    (Timer 2)
    (Fail 3))

  (enum Action u8
    (WantRead 0)
    (WantWrite 1)
    (WantTimer 2)
    (Ready 3)
    (Close 4))

  (enum Phase u8
    (Head 0)
    (Data 1)
    (Wait 2)
    (Send 3)
    (Done 4)
    (Error 5))

  (struct Step (layout 4 1)
    (inv (<= self.pos self.end) (<= self.end 64))
    (phase Phase 0)
    (action Action 1)
    (pos u8 2)
    (end u8 3))

  (fn header (params (n u8) (b (array u8 64))) Step
    (uses (read b))
    (bounds (stack 64) (steps 41))
    (body
      (when (== n 1)
        (body
          (let k (at b 0))
          (when (> k 63)
            (body (return (Step Phase.Error Action.Close 0 0))))
          (when (> k 0)
            (body (return (Step Phase.Data Action.WantRead 1 (+ k 1)))))))
      (return (Step Phase.Error Action.Close 0 0))))

  (fn advance (params (s Step) (n u8)) Step
    (uses (read s))
    (bounds (stack 88) (steps 73))
    (body
      (when (or (== n 0) (> n (- s.end s.pos)))
        (body (return (Step Phase.Error Action.Close 0 0))))
      (let p (+ s.pos n))
      (when (> p s.end)
        (body (return (Step Phase.Error Action.Close 0 0))))
      (when (== s.phase Phase.Data)
        (body
          (when (== p s.end)
            (body (return (Step Phase.Wait Action.WantTimer p s.end))))
          (return (Step Phase.Data Action.WantRead p s.end))))
      (when (== p s.end)
        (body (return (Step Phase.Done Action.Ready 0 0))))
      (return (Step Phase.Send Action.WantWrite p s.end))))

  (fn tick (params (s Step) (e Event) (n u8) (b (array u8 64))) Step
    (uses (read s b))
    (bounds (stack 176) (heap 0) (steps 256))
    (spec
      (ensures (echo-transition s e n b result)))

    (body
      (when (== s.phase Phase.Done)
        (body (return (Step Phase.Done Action.Close 0 0))))
      (when (== e Event.Bytes)
        (body
          (when (== s.phase Phase.Head)
            (body (return (header n b))))
          (when (== s.phase Phase.Data)
            (body (return (advance s n))))))
      (when (and (== e Event.Sent) (== s.phase Phase.Send))
        (body (return (advance s n))))
      (when (and (== e Event.Timer) (== s.phase Phase.Wait))
        (body (return (Step Phase.Send Action.WantWrite 0 s.end))))
      (return (Step Phase.Error Action.Close 0 0))))

  (fn main (params) u64
    (bounds (stack 360) (steps 1601))
    (spec
      (ensures (echo-tested result)))

    (body
      (var b (array u8 64))
      (put b 0 3)
      (var s Step (Step Phase.Head Action.WantRead 0 1))
      (set! s (tick s Event.Bytes 1 b))
      (set! s (tick s Event.Bytes 2 b))
      (set! s (tick s Event.Bytes 1 b))
      (set! s (tick s Event.Timer 0 b))
      (set! s (tick s Event.Sent 1 b))
      (set! s (tick s Event.Sent 3 b))
      (return (u64 (!= s.action Action.Ready))))))
```

Save the example as `echo.blade`. The six calls read a length of 3, read
2 then 1 byte, take the timer, then write 1 and 3 bytes. Success exits 0.

```sh
b=build/blade_rel
$b fmt echo.blade > build/echo.blade
$b build --nonfunc build/echo.blade -o build/echo
$b verify build/echo
build/echo
$b audit --status build/echo.blade
```

### What is checked

- `build --nonfunc` checks `pos <= end <= 64` at construction, structural
  work including callee budgets, termination in its supported fragment and
  zero mapping requests. Native verification checks the stack bound on the
  emitted control flow. It does not prove the timer fires or the peer reads.
- [Source audit](architecture.md#contract-proof-status) lists an empty
  `trust Echo`. The status report marks both invariants, both opaque
  postconditions and nine resource clauses unproved. Do not relabel the
  transition relation as proved because the cost and image checks passed.
  The struct invariant alone permits impossible phase/action combinations.
  Only feed back states from this initial state and these transitions.
- As a separate execution check, I tried all 256 header bytes. For each
  accepted length I tried all 256 first read counts and all 256 first write
  counts, including zero and overshoot. Both event encodings below passed.
  This is not exhaustive over traces.

### Make sans-I/O enforceable

`(uses (read s b))` declares no `linux`, syscall or `trust` capability.
**That declaration is not an effect proof in baseline Direct.** Replacing
the example with this negative control passed `build --nonfunc`, `verify`
and `audit --strict` with empty trust. The return value is independent of
the write. No execution of this control is needed.

```blade
(module Bad (export main) (import)
  (fn main (params) u64
    (uses)
    (bounds (stack 1024) (steps 1000))
    (spec (ensures (== result 0)))
    (body (call write 1 "x") (return 0))))
```

Proposed gate: `--sans-io Echo` on Direct build and audit. Check every
function in the named module and every transitive callee after resolution
and specialization, including private helpers. Require zero heap, zero
axioms in the protocol and no reachable trust. Infer effects from actual
primitives and argument roots, not just headers. Allow pure operators,
local writes and declared reads or writes through explicit, disjoint
arguments. Reject a capability outside `uses`, ambient state, raw pointers,
unknown aliasing, syscall wrappers, file descriptors used for I/O, clock,
randomness, tracing and unknown calls. Keep compiler traps visible. This
is deterministic computation with possible failure, not totality.

Use a closed primitive allowlist. Propagate summaries over the call graph,
reject unresolved cycles and report the path to the offending operation.
Recheck every selected manifest row and cache hit. Include the policy and
summaries in the cache identity. Require negative tests for the control
above, a private wrapper, a renamed import and an unused forbidden branch.
Show the checked closure separately from the declared trust list. Until
then, isolate the module, inspect the resolved calls and test with no live
provider. A grep for `linux` is not sufficient.

## Two alternative dispatchers

Keep `Step`, `header` and `advance`. Replace `Event` with this payload
enum. A timer can no longer carry a meaningless count. A read and a write
still need range checks. The driver now calls `(tick s (Bytes 2) b)` or
`(tick s (Timer) b)`.

```blade
(enum Event u8 (Bytes 0 u8) (Sent 1 u8) (Timer 2) (Fail 3))
```

### Rich events and match

The next two examples are proposed surface syntax. Their budget numbers
are ceilings to test, **not** measured bounds. Match on the event once.
Each payload binder exists only in its own case. Unexpected combinations
fall through to the error result. A new event breaks exhaustiveness.

```blade
(fn tick (params (s Step) (e Event) (b (array u8 64))) Step
  (uses (read s e b))
  (bounds (stack 1024) (heap 0) (steps 2048))
  (spec
    (ensures (echo-transition s e b result)))

  (body
    (when (== s.phase Phase.Done)
      (body (return (Step Phase.Done Action.Close 0 0))))
    (match e
      (case Bytes n
        (body
          (when (== s.phase Phase.Head)
            (body (return (header n b))))
          (when (== s.phase Phase.Data)
            (body (return (advance s n))))))
      (case Sent n
        (body
          (when (== s.phase Phase.Send)
            (body (return (advance s n))))))
      (case Timer
        (body
          (when (== s.phase Phase.Wait)
            (body (return (Step Phase.Send Action.WantWrite 0 s.end))))))
      (case Fail (body)))
    (return (Step Phase.Error Action.Close 0 0))))
```

### A restricted machine declaration

For comparison, group by state. This form names all six states and four
normal state/event pairs. Every other event in an active state takes the
failure arm. No implicit retry, clock, queue, callback or next tick.

```blade
(machine tick (params (s Step) (e Event) (b (array u8 64))) Step
  (uses (read s e b))
  (bounds (stack 1024) (heap 0) (steps 2048))
  (spec
    (ensures (echo-transition s e b result)))

  (in-state Head (inv (== s.pos 0) (== s.end 1))
    (on Bytes n (body (return (header n b)))))
  (in-state Data (inv (< s.pos s.end))
    (on Bytes n (body (return (advance s n)))))
  (in-state Wait (inv (== s.pos s.end))
    (on Timer (body (return (Step Phase.Send Action.WantWrite 0 s.end)))))
  (in-state Send (inv (< s.pos s.end))
    (on Sent n (body (return (advance s n)))))
  (terminal Done (body (return (Step Phase.Done Action.Close 0 0))))
  (failure Error (body (return (Step Phase.Error Action.Close 0 0)))))
```

Add one alternative to `decl` and two productions:

```ebnf
decl  ::= "(machine" name params type uses? bounds spec? state+
          "(terminal" name body ")" "(failure" name body ")" ")"
state ::= "(in-state" name inv? rule+ ")"
rule  ::= "(on" name name? body ")"
```

Use the first parameter's `phase` enum and the second parameter's event
enum. Require the result to have the same type as the state. Check each phase
exactly once, each event at most once per phase, payload binders as for
`match`, and a return on every arm. Reject unrecognized tags. Terminal
and failure arms must return their declared phase. Lower to one pure `fn`,
dispatching by phase then event, with guarded projections and an explicit
fallback. Keep the original arm spans. Use a single shared failure block
or charge duplicated work. Run cost, CT and stack checks on the actual
lowering. Never trust a source label as evidence for a branch.

Each `inv` must hold on entry and on every edge **into** its state, including
initialization and self-loops. Require checked preconditions at the public
boundary or emit entry guards. Generate target obligations at each return,
including helper results. Erase only proved predicates. Baseline Direct
cannot infer these phase-dependent postconditions through the helpers.
Reject an unsupported proof in checked mode or expose the cost and failure
of an explicit guard. A transition table without this check does not buy a
new safety guarantee.

### Syntax and audit cost

I ran [predict.Grammar](../test/predict.py) and `machine()` on scratch copies
of both grammars. **Zero LL(1) conflicts** in all twelve runs. Full examples
parsed with their extensions. Dropping the final close or replacing the
failure head failed. Count distinct action columns and their nonzero cells.
Core has one fewer token and the same remaining counts. The combinations
use the [expressiveness grammar](expressiveness_rfc.md#smallest-useful-language-changes)
with an expression subject and optional formals on functions, structs and
enums.

| Grammar | Rules | S1 tokens | States × columns | Edges |
| --- | ---: | ---: | ---: | ---: |
| Baseline | 33 | 73 | 71 × 50 | 242 |
| With machine | 35 | 78 | 87 × 55 | 270 |
| Cond and match | 35 | 77 | 78 × 54 | 262 |
| Also machine | 37 | 81 | 92 × 58 | 287 |
| Cond, match and generics | 37 | 80 | 88 × 57 | 284 |
| Also machine | 39 | 84 | 102 × 61 | 309 |

The last addition costs 4,824 bytes in the dense `u32` action table. Use
wide sparse offsets, regenerate tables and recheck caller stack peaks.
`machine` collides with `axiom` at slot 191 in the baseline lexer. A new
`(state` head would also capture existing bindings, hence `in-state`.
Check all files for collisions, preserve token IDs and format from the
surface tree alone. LL(1) says nothing about these issues.

Count from the opening declaration through the last close, including the
blank line. The printed dispatchers take **20, 26 and 16 lines** in order.
The table saves 4 lines over S1 and 10 over match. Counting list nodes
instead gives **51, 52 and 52**. These are layout examples, not results
from three canonical formatters. The baseline formatter takes 25 lines
for `tick`. The table makes phase coverage visible, but hides the default
handling for 12 of the 16 active pairs. Compact audit prints function
headers, not arms. Add an optional derived phase × event report including
fallbacks, terminal states and proof gaps **before** adding syntax.

### Native costs

I compared the first module to a hand-written rich-event version at
`b18f189`. It uses `(is e Bytes)` followed by `(let n (payload e Bytes))`,
the same `Sent` projection under its tag guard and `(is e Timer)`. No
`match` or `machine` compiler is assumed. Both modules ran under boot,
Dev and audited Release. Each executable in the two native modes passed
`verify`. Lowering any listed stack by one byte failed verification (8).
Lowering any step budget by one failed `--nonfunc` (53). Tighten callees
first. The two helper costs are identical.

| Per invocation or complete six-call fixture | S1 | Rich with explicit tests |
| --- | ---: | ---: |
| `header` stack bytes / steps | 64 / 41 | 64 / 41 |
| `advance` stack bytes / steps | 88 / 73 | 88 / 73 |
| `tick` stack bytes / steps | 176 / 256 | 184 / 263 |
| `main` stack bytes / steps | 360 / 1,601 | 408 / 1,642 |
| Dev / audited Release ELF bytes | 2,083 / 2,072 | 2,395 / 2,382 |
| Compact audit bytes | 287 | 280 |
| `build --nonfunc` median µs | 773 | 785 |
| Six ticks, amortized ns | 410 | 386 |

On Linux x86-64, Xeon 2.90 GHz, CPU 13, I timed one warm-up and 31 runs
per case using a monotonic host clock. Builds include process startup and
writing the ELF, without proof caching. For execution I looped the six
calls 200,000 times in an audited build, resetting the initial state and
asserting `Ready` each time. No I/O. Compare aggregate costs, not individual
instruction times. Compiler revisions differ and the run ranges overlap.
Rich events remove illegal argument combinations, not necessarily copies.
Do not claim faster code. Zero overhead for sugar would require the same
lowered CFG, copies, guards and machine budgets as hand-written dispatch.

## Reactor boundary

Give the driver a fixed array of connection slots. Each slot has one
outstanding request. For Echo, 256 slots cost `256 × (4 + 64) = 17,408`
bytes of protocol data, before alignment, handles, tokens, deadlines,
reactor queues and call frames. This is a storage estimate. The baseline
invariant pass does not generally support arrays of checked structs. Keep
the checked value local and validate slot fields on load, or use plain
states with a separate checked plan as in Frames. Cap
poll output at 32 records, one per slot per round. Rotate the starting
slot for fairness and stop accepting new work when the pool is full.
Process at most one tick per record. That charges at most 8,192 S1 tick
steps per round **plus** poll, validation, copies, queue and loop work.
Sequential calls reuse stack. Bound the driver's live frame plus the
largest nested call, not 32 suspended stacks. A finite driver needs an
explicit round budget. Neither steps nor bounded storage limits kernel
wait time or proves service completion.

### Readiness first

On Linux create the epoll instance with `epoll_create1`. Use nonblocking
streams (`O_NONBLOCK`) and `epoll_ctl` to watch only the requested
direction. Store a slot and generation in the event token, not just a
reusable fd. Bound `epoll_wait` by the record cap and nearest deadline.
Check generations before dispatch. A readiness indication is not a byte
count. Attempt one bounded read or write, consume only its result and
update interest. Handle short operations, retry interrupted calls in a
later round and retain interest on `EAGAIN`. Distinguish EOF from no
progress. Drain readable data before treating a hangup as EOF. Disable
write interest when idle. Level triggering permits a bounded visit. An
edge-triggered version must remember unfinished drains across rounds.

For ordinary synchronous socket operations the buffer loan ends on syscall
return. Use that simpler lifetime first. The Frames prototype separates a
72-byte state from a 32-byte checked plan. Its streaming `frame-step`
copies input up to a frame boundary and reports consumption for replay of
the suffix. It budgets 352 stack bytes and 5,201 steps. It handles EOF
while draining a reply, unlike the one-shot example.

### Completions need a different owner

`io_uring_setup` returns ring parameters. Check offsets, lengths and
capacity before mapping the submission queue (SQ), completion queue (CQ)
and submission entries. Fill entries and tokens before publishing the SQ
tail with release ordering. Use `io_uring_enter` to submit or wait. Acquire
the CQ tail before reading entries, then release consumed space. Respect
wraparound and capacity on both queues. Ring memory and any registration
cost must appear in reactor budgets, not in the zero-heap protocol.
Require target-specific ordering primitives, not an assumption that x86
ordering works on ARM. See `epoll(7)`, `io_uring(7)`, `io_uring_register(2)`
and `io_uring_prep_cancel(3)` for the ABI boundaries.

A pending read grants the kernel exclusive **write** access. A pending
write requires the bytes to remain stable. Treat both as exclusive for a
first implementation. A disjointness check at submission says nothing
about the next tick. A returned stack frame, a copied slice descriptor or
a timeout that frees a slot can invalidate the loan. Registration fixes
neither aliases nor logical reuse.

For one-shot, single-completion operations only:

1. `Free → Prepared`: reserve a private fixed slot. Validate direction,
   range and a fresh (slot, generation, operation) token. Copy in a write
   or reserve unaliased read space. No raw address escapes the provider.
2. `Prepared → InFlight` **before publication**. Do not infer release from
   a short submission, interrupted wait or consumed SQ entry. Stop new
   admissions on uncertain ownership. Preserve and reconcile the ledger.
3. `InFlight → Cancelling` on timeout. Submit cancel with a distinct token
   naming the target. A cancel completion, even success, is **not** the
   target completion. The target can win the race. Track the two results
   in either order. Notify the protocol at most once and discard late
   application data without dropping the ownership record.
4. Reap the matching final target CQ entry before reading or releasing
   its buffer. Validate counts and copy out only the successful read
   prefix. Keep the token reserved until any cancel completion also
   arrives. Only then recycle the slot and increment the generation.
   Drain before unregistering, unmapping or returning. Never wrap into a
   live generation. Quarantine on an unknown, missing or duplicate token.
   If safe draining fails, fail closed without returning a live stack loan.

Reject multishot and operations with later buffer-release notifications
under this rule. A future registered pool needs stable storage for the
entire reactor lifetime and a checked exclusive lease across calls.
Without that, prefer a private staging copy inside a bounded batch that
waits for all completions. The `67e8fe9` prototype uses eight private
8,192-byte stack slots, not a persistent async pool. Its ledger check is
not a proof of kernel behavior, memory ordering or caller disjointness.

### Measurements and replay

I ran `test/blade/check_async_io.sh` from `f84b9da` with the baseline
compilers. The pure protocol passed 64 deterministic replays across four
modes and six native verifications. The live epoll exercise exchanged
3,072 bytes. The ring test at `67e8fe9` checked 40,320 completion orders,
24 negative controls and two live native runs. **Live is not verified.**
The isolated syscall4 and syscall6 probes both failed baseline native
verification with exit 8. Do not substitute a raw release run for an
audited build. Keep kernel assumptions in the provider's trust report.

I repeated the ring test's raw Release pipe benchmark on CPU 13, one
warm-up and 31 samples. Each sample pairs 512 one-byte writes and reads in
64 batches. Median elapsed times were **232,296 ns** for direct syscalls,
**265,570 ns** for epoll and **402,714 ns** for the ring. The latter
includes setup, staging and teardown. Epoll waits once per readable batch.
This measures a ready pipe, not many idle connections, storage concurrency
or a long-lived ring. It does not justify adding a ring to every driver.

### Swap providers, not protocols

Let `Driver` import `Wire` and `Reactor`. Define `Batch` once in `Wire`.
Each `Reactor` exports `poll` with `(params (q (ref Batch)) (now u64))`,
returning a `u64` count. The driver calls `(poll (ref q) now)`. Pass
bounded request and result arrays, stable slot IDs and generations, never
kernel pointers. Return zero for no completions. Validate counts, ranges
and tokens before exposing input. Keep effects in provider-specific
helpers and report them transitively. Do not infer purity from matching
public headers.

Use [manifest selection](conditional_compilation_rfc.md) as in this
five-row probe:

```blade
(module Platforms
  (export)
  (import)

  (meta rows
    (row net x86_64-linux release)
    (row batch x86_64-linux release (flag ring))
    (row arm arm64-linux release)
    (row web wasm32 release)
    (row replay x86_64-linux dev (flag dst)))

  (meta source Wire "wire.blade" true)

  (meta source Driver "driver.blade" true)

  (meta source Reactor "epoll.blade"
    (and (target x86_64-linux) (not (or (flag ring) (flag dst)))))

  (meta source Reactor "ring.blade" (and (target x86_64-linux) (flag ring)))

  (meta source Reactor "arm.blade" (target arm64-linux))

  (meta source Reactor "host.blade" (target wasm32))

  (meta source Reactor "mock.blade" (flag dst)))
```

At `b9c5d7c`, `check --manifest platforms.blade --all-targets` and all-row
audit selected five stub providers. Different public postconditions were
rejected. With one shared contract, native builds returned the expected
provider IDs 1, 2 and 5. This tests selection, **not** five live reactors.
ARM64 needs its own Linux ABI. For Wasm, exchange bounded offsets and
lengths through host-owned linear memory. Validate every range, forbid
host reentry and return to the host rather than blocking the guest.
Foreign manifest rows check source, not executable backend support.

For deterministic simulation (DST), replace the clock and I/O with a
bounded event tape. Log seed, slot, generation, logical time, offered
bytes, consumed prefix and returned action. Specify ties, for example
completion before timeout then slot order. Replay identical traces across
Dev, Release and the mock host. Include split headers for wider protocols,
coalesced frames, short writes, stale completions, timeouts in both orders,
EOF and saturated queues. Assert no overlapping leases, duplicate delivery
or reads of uninitialized bytes. A timeout must not give a mock stronger
cancellation guarantees than the real provider.

## Would stackless await help?

An await on a partial write needs a resume tag, the live end and cursor,
a stable slot identity and a pending operation. Echo already represents
the first three values in `Step` and keeps identity with the owner. A
stackless lowering must split control flow at suspension points, spill live
values into an explicit frame and return a request. Resume by matching the
tag on the next poll. Even an immediately ready operation must yield or
consume a statically bounded amount of inline work. Otherwise a loop of
ready operations can violate the poll budget without using more stack.

A saved `(ref Step)` into the frame becomes stale if the frame moves.
Copying the frame can duplicate ownership. A slice into a caller's locals
cannot outlive the call. Store a checked slot, generation, offset and
length instead. Reborrow for one poll only, after checking generation and
lease status. Reject references, borrowed slices, raw pointers and
unresolved loans live across suspension. Count nested child frames in the
parent layout. Reject recursive suspension, implicit allocation, unbounded
fan-out and hidden cleanup on cancellation.

Require `blade audit` to show frame size, alignment, maximum simultaneous
frames, resume alternatives, per-poll stack, heap and steps, cancellation
paths, trust and the status of each claim. Keep origin spans for generated
code. Recompute costs and CT policy after lowering. Verify the final ELF,
not just the source model. A public tag may drive dispatch only when the
proof supports that classification. Neither conversion to an enum nor
`match` declassifies a value. Keep secret-dependent work inside checked
CT kernels. Do not schedule, index, time out or vary message lengths on
secret data. Echo assumes public lengths and progress and makes no CT
claim. Native CT checks do not prove network timing independence.

## Implementation order and stop conditions

These are **review caps on added lines**, not forecasts or measured patch
sizes. Count canonical compiler source including generated tables. Count
cache and `boot/boot.lisp` separately. Exclude tests and docs.

| Order | Scope | Compiler | Cache | Boot |
| --- | --- | ---: | ---: | ---: |
| Now | Explicit ticks, positional returns, DST and epoll library | 0 | 0 | 0 |
| Next | Direct effect closure and audit gate | 420 | 48 | 0 |
| Then | Derived state/event coverage report | 180 | 0 | 0 |
| Conditional experiment | Restricted machine lowering and proof obligations | 720 | 64 | 80 |
| Reject for now | General await, hidden scheduler or escaping kernel loans | 0 | 0 | 0 |

The effect gate is a Direct check, not a boot guarantee. For machine syntax,
boot must recognize and erase contracts while emitting the same dispatch
and binder scopes as Direct. A general coroutine pass would also need
liveness, layout, resume edges and cleanup logic in the 560-line baseline
boot compiler or a second trusted expander. Do not add either on the
strength of this example. Require a second protocol, smaller audited code
or clearer checked invariants, comparable compile timings, identical
manual-lowering costs, canonical formatting, boot erasure parity and both
native fixed points before adopting new syntax. Stop for review at any cap.
