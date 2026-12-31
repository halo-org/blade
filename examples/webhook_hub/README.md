# Signed webhook relay

Run these commands in Bash at the repository root after bootstrapping
Blade. The ingress program sends its accepted events to the delivery
program over a trusted local pipe. Both programs use public test keys
or fixtures. Do not expose them as a service.

```sh
d=examples/webhook_hub
build/blade audit --strict --nonfunc --std $d/{admission,core,core_test}.blade
build/blade test --nonfunc --std $d/{admission,ingress}.blade
build/blade test --nonfunc --std $d/{core,relay,replay}.blade
build/blade build --nonfunc --std $d/{admission,ingress}.blade -o build/ingress
build/blade build --nonfunc --std $d/{core,relay,linux}.blade -o build/deliver
build/blade verify build/ingress
build/blade verify build/deliver
build/ingress | build/deliver -
```

Ingress sends eight HTTP requests through MemNet at each chunk width
from 1 to 17 bytes. Each POST carries a UUIDv7 as its entire body. The
UUID timestamp and raw body are signed with HMAC-SHA256. The endpoint
selects the key. Ingress rejects a modified tag, a wrong endpoint key
and timestamps more than 30 milliseconds from virtual time 1000. Each
endpoint gets a one-token burst and two tokens per second. The eight-row
store rejects duplicate serials before charging a token. The serial is
the low 62 bits of the UUID and must be nonzero and unique per endpoint.

Ingress emits the last run's accepted records in a single 76-byte write.
Each record holds a route digit (`1` for orders, `2` for alerts), the
36-byte UUID and a newline. With `-`, the delivery driver expects both
records in that order in one read. It checks the framing, not the
signature. Without arguments it uses the same two records as fixtures.

Both delivery drivers use a FIFO channel and the same HTTP exchange.
The Linux driver opens an ephemeral loopback listener. The replay uses
MemNet with 1 to 17 byte transfers and separately injects a 50 ms task
timeout and a connection reset. The warehouse accepts the second attempt.
The pager returns 503 three times, so the job enters the dead-letter
state after retries spaced 10 and 20 ms from the previous completion.
This example does not persist the queue. Attempt latencies are simulated,
not wall-clock measurements. A one-millisecond histogram gives exact
percentiles for the accepted 1 to 62 ms range and a 128-bit sum.

The strict audit covers the pure admission and delivery state machines
and their checks. The entry points test the signature, HTTP, scheduling
and transport adapters. Delivery exits silently with status zero when
its checks pass.
