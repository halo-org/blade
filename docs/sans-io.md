# Build and replay a Sans-I/O service

Keep the protocol independent of the device. The caller supplies storage.
The service requests operations through algebraic effects. A handler decides
whether a read consumes standard input or a test buffer. Run the examples
from the repository root after the [bootstrap](architecture.md).

## Trace a request through the status board

```sh
board=examples/status_app
build/blade_rel build --nonfunc --std=LinuxHost "$board/app.blade" \
  "$board/driver.blade" "$board/page.blade" "$board/status.blade" -o build/status
build/blade_rel verify build/status
printf 'GET /status HTTP/1.1\r\nHost: demo\r\n\r\n' | build/status
```

Expect HTTP 404 and process status zero. A new [board](../examples/status_app/README.md)
has no message. The program waits for EOF and processes up to three HTTP/1.1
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
This tests the same driver with short transfers, write errors and regressing
ticks. The replay exits silently on success.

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

The second command illustrates the difference between checking a budget
and proving a response correct. The `status-transcript` term in the session
contract is uninterpreted. Test the response bytes in replay rather than
assuming that contract was [proved](verification.md).

## Replay three batch services

Each replay provides its own `main` and handles `Console` and `Clock` in
memory. Run all three in a subshell that stops at the first failure. Each
replay exits silently with status zero on success.

```sh
(
  set -e
  for name in cap_gateway webhook_relay mux_broker; do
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

These services sample the clock before and after reading. They reject
intervals over five seconds but cannot interrupt a blocked read. A write
failure can leave a prefix on the device. Check the exit status before
using the output. The demonstration keys are public test data.
