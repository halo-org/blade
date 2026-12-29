# Build and replay a Sans-I/O service

Run one protocol against a Linux pipe and an in-memory transcript. The
service requests operations through algebraic effects. A handler decides
whether a read consumes standard input or a test buffer. Both builds use
the same driver and protocol logic. Start in the repository root after
[bootstrapping](architecture.md).

## Trace a request through the status board

```sh
board=examples/status_app
build/blade_rel build --nonfunc --std=LinuxHost "$board/app.blade" \
  "$board/driver.blade" "$board/page.blade" "$board/status.blade" -o build/status
build/blade_rel verify build/status
printf 'GET /status HTTP/1.1\r\nHost: demo\r\n\r\n' | build/status
```

Expect `HTTP/1.1 404 Not Found` and process status zero. The request
succeeded but a new [board](../examples/status_app/README.md) has no
message. The program waits for EOF and processes up to three HTTP/1.1
requests in one batch. It does not listen on a socket.

1. [LinuxHost.main](../src/std/entry/host_linux.blade) handles `Console`
   around `App.app`. The [effect declaration](../src/std/system/host.blade)
   gives `read-in` a writable byte slice and `write-out` a readable one.
   The `with Console` clause inside `handle` supplies the Linux operations.
   The compiler [specializes](../src/direct_effects.blade) calls for that
   handler.
2. [App.app](../examples/status_app/app.blade) passes ticks 0, 1 and 2 to
   the [driver](../examples/status_app/driver.blade). The driver declares
   `(uses Console)`, retries short transfers and owns both buffers. It reserves
   513 input bytes to detect batches larger than 512.
3. [Status.session](../examples/status_app/status.blade) takes disjoint
   input and output slices. It handles `Clock` with a local timeline and
   `Store` with a local board. This pure module can mutate caller storage
   without performing external I/O. It requires room for 2,304 output bytes.
   A zero return means failure. Otherwise the driver writes only the
   returned prefix.

Replace the Linux entry with a [memory handler](../examples/status_app/replay.blade).
This entry supplies its own `main`, so use `--std` without `=LinuxHost`.
The replay tests short transfers, write errors and regressing ticks.
It exits silently with status zero on success.

```sh
board=examples/status_app
build/blade_rel build --nonfunc --std "$board/replay.blade" \
  "$board/driver.blade" "$board/page.blade" "$board/status.blade" -o build/status-replay
build/blade_rel verify build/status-replay
build/status-replay
```

## Check the storage and work budgets

```sh
board=examples/status_app
build/blade_rel cost --std=LinuxHost "$board/app.blade" \
  "$board/driver.blade" "$board/page.blade" "$board/status.blade"
build/blade_rel inspect --why-unproved Status.session --std \
  "$board/status.blade" "$board/page.blade"
```

`cost` runs the checks of `build --nonfunc` without writing an executable.
These include struct invariants such as the board's 32-byte message limit.
An explicit `bounds` sets ceilings. Omit its heap field to allow zero heap
bytes. Omitting `bounds` entirely enables resource checks for the whole
build and infers the missing limits.

Follow `via` from `App.app` to the calls that determine its costs. Stack
peak includes callees. Heap counts requested bytes, not live storage. Steps
measure work, not elapsed time. For heap and steps, `charged` uses declared
callee limits when present. `inferred` uses bodies instead. The budget must
cover `charged` even when `inferred` is lower.

The second command reports `(uninterpreted-term status-transcript)`.
Checking the budget does not prove the response correct. Use replay to
check specific bytes and [audit](verification.md#read-an-audit) to find
which parts of the contract have evidence.

## Replay bounded batches

Each replay provides its own `main` and handles `Console` and `Clock` in
memory. Each build checks the resource limits. Each replay checks concrete
transcripts and exits silently with status zero on success. The subshell
stops at the first failure.

```sh
(
  set -e
  for name in cap_gateway webhook_relay mux_broker job_scheduler policy_router; do
    dir=examples/$name
    build/blade_rel build --nonfunc --std "$dir/replay.blade" \
      "$dir/logic.blade" "$dir/service.blade" -o "build/$name-replay"
    build/blade_rel verify "build/$name-replay"
    "build/$name-replay"
  done
)
```

- [Capability gateway](../examples/cap_gateway/README.md). Parse one
  544-byte HTTP/2 request, verify the signed capability and check its CBOR
  destination against `192.0.2.0/24` and port 443. This authorizes a
  destination, not a caller. The gateway never connects to it.
- [Webhook relay](../examples/webhook_relay/README.md). Check up to 128
  signed CBOR records. Stage output in input order and detect duplicate
  IDs with a fresh B-tree. Discard the staging buffer and tree on failure.
  The tree only covers this batch.
- [Multiplexing broker](../examples/mux_broker/README.md). Authenticate one
  record before routing. Append deliveries to a byte ring in ascending
  stream order per publication. Discard the ring on failure. Seal the reply
  only after routing succeeds. The Linux adapter reads a separate local
  key on descriptor 3. Counters restart on every run.
- [Job scheduler](../examples/job_scheduler/README.md). Validate four jobs
  before dispatch. Retry blocked jobs and report completions followed by
  dead letters. Dispatch computes a plan. It does not execute submitted
  jobs. The [replay](../examples/job_scheduler/replay.blade) checks the
  exact read deadline and a one-nanosecond overrun.
- [Policy router](../examples/policy_router/README.md). Select the longest
  matching IPv4 or IPv6 prefix and check the token's rights. The service
  writes a receipt first. The [replay](../examples/policy_router/replay.blade)
  checks both streams. An incomplete receipt prevents a response.

All five sample the clock before and after reading. The first three allow
five seconds. The scheduler and router use authenticated limits of one to
eight seconds. The scheduler's dispatch ticks are separate from this clock.
No timeout check can interrupt a blocked read. A write failure can leave
an output prefix even after successful validation. Check the exit status
before using the output. The demonstration keys are public test data.

For a service that replies before EOF, follow the [RESP tutorial](tutorials.md).
It shows how to check both a successful reply and the prefix retained on
failure.
