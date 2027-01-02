# Deterministic tasks and parallel byte ranges

Choose `Tasks` to control which task runs next and when a timeout wins.
Choose `Parallel` to run independent byte ranges on Linux threads. Both
use caller-owned storage and zero heap. A deterministic scope does not
create threads. Parallel workers do not share a task scheduler.

## Run a deterministic scope

`DetScope` owns a copy of a `Timers.VirtualClock`. Pass up to 32 `TaskSlot`
entries to `scope-run`. It initializes the slots and calls the
`TaskDriver.poll` effect with a zero-based slot ID, the current tick, a
stop flag and an output `TaskPoll`. Use `task-reply` to set the state and
value. A `Pending` value is a relative delay. A `Succeeded` or `Failed`
value is the task's result. The driver must fit the poll budget of 8192
stack bytes and 65536 steps including the call site.

The scope advances directly to the next deadline. Addition saturates at
the largest `u64`. Equal deadlines run in scheduling order. Initial tasks
are enqueued in slot order, and a rescheduled task goes behind existing
ties. Replay requires the same initial clock, task order and poll replies.
A handler that reads wall time or a live socket must capture those inputs
if it needs replay.

| Constructor | Completion rule |
| --- | --- |
| `scope-all clock` | Wait for every task. Return `Complete` if all succeed, otherwise `Failed`. |
| `scope-race clock` | The first terminal reply wins, even a failure. |
| `scope-race-ok clock` | Stop at the first success. Return `Failed` if none succeed. |
| `scope-hedge clock delay` | Start slot zero immediately and schedule all other starts after the delay. Take the first success. |
| `scope-with-timeout clock delay` | Wait for all tasks or return `TimedOut`. The deadline is queued first and wins a tie. |

`ScopeResult.completed` counts successes and failures. A winning success
has status `Won`. On failure, `winner` identifies the first failed slot if
there is one. On `Complete` or `TimedOut`, `winner` equals the slot count.
Check the status and index before reading a slot. An empty all or timeout
scope completes immediately. An empty race or hedge fails.

After 64 normal polls still pending on one slot, the scope returns
`Exhausted` and identifies that slot. Before returning for any reason,
it marks every pending slot cancelled, then polls them in slot order
with `stop` set at the current tick. This includes delayed tasks that
never started. A handler may reply `Pending` during cleanup but must
reply `Stopped` within 64 stop polls. Otherwise an assertion fails.
`Stopped` is not a normal completion. No slot remains pending on return.
`completed + cancelled` equals the slot count.

### Replay a hedge

`scope-delays` supplies a driver for a matching array of
`TaskDelay delay success value` records. Here the backup starts at tick
2 and succeeds at tick 5. The primary would have completed at tick 10.

```blade
(module Retry
  (export main)
  (import Tasks Timers)

  (contract main (params) (returns u64) (uses))

  (fn main ()
    (let (mut s) (type DetScope (scope-hedge (clock-init) 2)))
    (let (mut slots) (type (array TaskSlot 2)))
    (let (mut jobs) (type (array TaskDelay 2)))
    (set! (at jobs 0) (TaskDelay 10 true 100))
    (set! (at jobs 1) (TaskDelay 3 true 200))
    (let r (scope-delays (mut-ref s) slots jobs))
    (assert (== r.status ScopeStatus.Won))
    (assert (== r.winner 1))
    (assert (== (at slots 1 value) 200))
    (assert (== r.cancelled 1))
    (assert (== (scope-now (ref s)) 5))
    (return 0)))
```

Save each example in its own file. From the repository root, use
`blade inspect --contracts --std FILE.blade` to read the linked interfaces
and `blade test --std FILE.blade` to verify and run the program. If a
proof in `Tasks` or `Parallel` fails, the command stops with `E006` before
executing any assertions.

### Share cancellation and backpressure explicitly

- A `CancelToken` starts clear with `cancel-init`. `cancel-trigger` sets it
  permanently. A driver can check `cancel-is-set`. The scheduler's stop
  flag is separate. Triggering a token does not preempt a poll.
- `chan-init` borrows 1 to 65535 bytes for a FIFO `Channel`. `chan-try-send`
  returns false without writing if full or closed. `chan-try-recv` returns
  a byte as `u64` or 256 when empty. After `chan-close`, queued bytes are
  still readable. `chan-drain` moves bytes into a `ByteRing` until empty
  or out of room. These operations are not thread synchronization.
- `breaker-init threshold cooldown` requires a positive threshold.
  `breaker-record` resets consecutive failures on success and opens the
  `CircuitBreaker` at the threshold. Once the virtual cooldown expires,
  `breaker-allow` admits one probe and enters `HalfOpen`. Record its
  result to close the breaker or start another cooldown. Further calls
  are denied until the probe reports.

## Split byte work across cores

Instantiate `par-for-ranges` or `par-map-u8` with a result type and an
operation taking `(acc u64) (index u64) (byte u8)`. Both take mutable
data, the requested worker count, a mutable slice of `ParStack` and a
`u64` initial value. The caller needs `linux` and must propagate the
`Parallel.scoped-address` trust dependency in an explicit `uses` clause.
Do not pass a `local` value, a loan of one or a closure capturing one to
a worker. Each range starts with the same initial value. The index is
relative to the whole input, not the range. The next accumulator is the
operation's result converted to `u64`.
`par-map-u8` also stores its low byte in place. `par-for-ranges` leaves the
bytes unchanged.

```blade
(module Counter
  (export main)
  (import Parallel Bytes)

  (contract count-zero (params (acc u64) (index u64) (x u8)) (returns u64))

  (fn count-zero (acc index x) (return (+ acc (u64 (== x 0)))))

  (instance count-ranges par-for-ranges u64 count-zero)

  (contract main (params) (returns u64) (uses (trust Parallel.scoped-address) linux))

  (fn main ()
    (let (mut data) (type (array u8 4096)))
    (let (mut stacks) (type (array ParStack 1)))
    (set! (at data 2048) 7)
    (let r (count-ranges data 2 stacks 0))
    (let n (+ (at r.values 0) (at r.values 1)))
    (assert (== n (count-byte data 0)))
    (return 0)))
```

`ParResult.values` holds one final accumulator per range in input order.
Combine only the first `ranges` entries. Summing zero-based counts agrees
with sequential `Bytes.count-byte` here. An arbitrary fold need not give
the same answer when split.
For a pointwise map, ignore the accumulator if the output must be
independent of range boundaries.

- Input is limited to 1048576 bytes. The number of ranges is the smaller
  of the requested count, eight and the input length, with a minimum of
  one. An empty input returns the initial value in its single range.
- `par-chunk-bounds start n remaining` requires `start <= n` and a positive
  number of remaining ranges. It returns the exclusive end. Each
  range takes the ceiling of the remaining bytes divided by the remaining
  ranges. Ranges are contiguous and disjoint.
- The caller runs the last range. Provide up to seven disjoint `ParStack`
  records of 16384 bytes each, separate from the data. A missing stack or
  failed `clone` runs that range on the caller instead. `spawned` counts
  actual children. Fallback does not change the partition.
- On Linux x86-64 each child gets a page-aligned stack top and at least
  8192 bytes of stack space. The parent waits with `futex` until Linux
  clears the child's completion word on exit. If the word is still set
  after 4096 waits, the join fails an assertion. The parent joins before
  returning and clears the stack records used for launch attempts. Keep
  storage exclusively available until the call returns.

The Linux thread and wakeup semantics are trusted syscall assumptions.
The step budget is not a deadline on a blocking wait. Worker completion
order and the number of cores actually used are unspecified.
