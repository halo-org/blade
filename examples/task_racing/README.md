# Race two cache replicas

Run 720 deterministic schedules twice. Each schedule varies both replica
latencies from 0 to 5 ticks and both HTTP responses between 200 and 503.
The five policies wait for all replies, race to the first reply, race to
the first success, delay the backup by three ticks or impose a three-tick
deadline. A separate run checks breaker recovery and an immediate timeout.

Run from the repository root after building Blade:

```sh
d=examples/task_racing
build/blade audit --strict --nonfunc --std "$d/core.blade" "$d/check.blade"
build/blade audit --status --nonfunc --std "$d/core.blade" "$d/main.blade"
build/blade build --nonfunc --std "$d/core.blade" "$d/main.blade" -o /tmp/task_racing
build/blade verify /tmp/task_racing
/tmp/task_racing
```

Expect `replayed=720 cancelled=432 p95_ticks=5`. The counters include each
schedule once. No real sockets, wall clock or heap are needed.

`MemNet` carries both HTTP exchanges before the race. The task driver
schedules delivery of those replies on a virtual clock. A cancelled task
sets its token and must acknowledge cancellation on the next poll. Each
task closes its own client handle. The example checks for zero remaining
connections and drains both completion IDs from a bounded channel.

The strict audit covers the scheduling rules in `core.blade`. The
integration run checks status, winner, completion count and time against
those rules. Replays also compare cancellation, completion order and poll
counts. The full audit includes open contracts and handler bounds from
`Tasks` and its dependencies.
