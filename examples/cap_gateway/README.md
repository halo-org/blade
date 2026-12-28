# Check a signed destination over HTTP/2

Send one binary request to standard input and close it. The gateway returns
HTTP status 200 and the body `ok` followed by LF only if a signed capability
permits a destination in `192.0.2.0/24` on port 443. It checks the signed
destination, not the caller's address. It never opens a network connection.

From the repository root, run `./bootstrap.sh build` once. Then build the
Linux adapter and send the sample for `192.0.2.7:443`. The command leaves
out the newline at the end of [sample.token](sample.token).

```sh
gw=examples/cap_gateway
build/blade_rel build --nonfunc --invariants --std "$gw/linux.blade" \
  "$gw/logic.blade" "$gw/service.blade" -o build/gateway
build/blade_rel verify build/gateway
sample() {
  printf 'PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n'
  printf '\000\000\000\004\000\000\000\000\000'
  printf '\000\000\011\001\004\000\000\000\001\203\207\204\001\004gate'
  printf '\000\001\344\000\001\000\000\000\001'
  head -c 484 "$gw/sample.token"
}
sample | build/gateway >build/gateway-response
od -An -tx1 build/gateway-response
```

The 40-byte response contains empty SETTINGS, a SETTINGS acknowledgment,
HEADERS with `:status 200` and a final DATA frame. The dump ends in
`6f 6b 0a`. Check the exit status before using the response. A write error
can leave a prefix on standard output.

In the same shell, append a byte. The gateway must exit with status 1
without writing a response. These checks print nothing on success.

```sh
if { sample; printf x; } | build/gateway >build/rejected; then
  exit 1
else
  test "$?" -eq 1
  test ! -s build/rejected
fi
```

## Request and trust boundaries

[Gateway](logic.blade) accepts one 544-byte request. The client preface and
empty SETTINGS occupy 33 bytes. On stream 1, HEADERS with END_HEADERS
carries a fixed nine-byte HPACK block for `POST https://gate/`. DATA with
END_STREAM carries a 484-byte [capability](../../src/std/encoding/token.blade).
The gateway checks both flow-control windows. It does not implement TLS,
general HPACK decoding, multiplexing or persistent connections.

The gateway verifies the Ed25519 signature, target `[7, 23, 1]` and interval
`issued <= now < expires` before interpreting the payload. The payload must
be one canonical CBOR array `[IPv4 text, 443]`. The sample is valid from
zero up to but not including the clock failure value. The replay publishes
the signing seed, so anyone can issue these demonstration tokens. There is
no replay protection. Do not use this key or these tokens for access control.

[The service](service.blade) uses only Console and Clock. It retries short
transfers. The clock must advance by zero to five seconds from before the
first read to EOF. Failed or decreasing readings reject the request. These
are monotonic nanoseconds, not wall time. This check cannot interrupt a
blocked read. The [Linux adapter](linux.blade) returns 0 on success and 1
on rejection or I/O failure.

## Replay without Linux I/O

```sh
gw=examples/cap_gateway
build/blade_rel build --nonfunc --invariants --std "$gw/replay.blade" \
  "$gw/logic.blade" "$gw/service.blade" -o build/gateway-replay
build/blade_rel verify build/gateway-replay
build/gateway-replay
```

Replay exits silently with status 0. [The replay](replay.blade) drives the
same service through 576 combinations of transfer sizes 1 through 16,
read and write fault masks, and nine clock schedules. It checks the status,
clock calls, input consumed, output bytes and untouched buffer space. It
also tries every truncated request and short output capacity, flips each
framing byte in turn, changes a signature and signs invalid destinations,
wrong scopes and malformed CBOR.

All 23 functions declare zero heap. The examples suite checks the stack
and step budgets by reducing each by one. The native entry needs 6,760
stack bytes and the replay entry needs 8,568. The budgets cover Blade code,
not the time spent waiting for the host. The proof guards check properties
such as frame metadata, message lengths, clock policy and transfer bounds.
The replay tests the combined authorization decision and response bytes.
