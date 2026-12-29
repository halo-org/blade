# Route one HTTP request with a capability token

The router answers one question. May the holder of this token use the
requested operation on this destination? It selects the most specific
matching IPv4 or IPv6 network and checks the rights for that network.
It does not open a socket or carry out the operation.

## Run the Linux adapter

Run `./bootstrap.sh build` from the repository root first. The example key
is public test data. The request asks to look up `192.0.2.127` with right 1.

```sh
router=examples/policy_router
build/blade_rel build --nonfunc --invariants --std "$router/linux.blade" \
  "$router/logic.blade" "$router/service.blade" -o build/policy-router
build/blade_rel verify build/policy-router
printf %s 0123456789abcdef0123456789abcdef >build/demo.key
{
  printf 'POST /route HTTP/1.1\r\nHost: router\r\nContent-Length: 80\r\n\r\n'
  printf 'PR01\007\001\001\003\013'
  printf %s 192.0.2.127
  head -c 28 /dev/zero
  printf '\257\223\235\100\325\274\310\163\122\122\202\366\331\040\230\332'
  printf '\344\015\063\177\173\257\124\255\301\241\130\313\011\151\054\332'
} >build/request
build/policy-router 3<build/demo.key <build/request 2>build/receipt
```

The response is `HTTP/1.1 200 OK` with the three-byte body `A4` and LF.
The receipt in `build/receipt` has three lines. `H+` means the HTTP frame
passed, `K+` means the tag matched and `A4` names the chosen route.

Replace the last byte of the tag without changing the request length.

```sh
{ head -c 137 build/request; printf X; } >build/tampered
if build/policy-router 3<build/demo.key <build/tampered 2>build/rejection; then
  exit 1
else
  test "$?" -eq 1
fi
```

The response is `HTTP/1.1 403 Forbidden` with `NO` and LF. This time the
receipt reads `H+`, `K-`, `NO`. An invalid HTTP frame gets `H-`, `K-`, `NO`.
A valid token without the required right gets `H+`, `K+`, `NO`. Keep the
receipt separate from the public response.

## Request and policy

Supply exactly 32 key bytes on descriptor 3 and exactly 138 request bytes
on standard input. Both streams must end at EOF. Use the 58-byte HTTP/1.1
header above, including its field order and CRLF delimiters. The router
uses `Http1` to validate the request line, fields, fixed body and end of
message. It accepts no extra fields, chunked body or second request.

The body is an 80-byte binary token. Offsets start at zero. Integers are
unsigned single bytes.

| Offset | Meaning |
| --- | --- |
| 0–3 | ASCII `PR01` identifies this protocol. |
| 4 | Audience 7 identifies this router. |
| 5 | Rights mask. Combine route bits below and bit 16 for reservations. No other bits are valid. |
| 6 | Operation 1 for lookup or 2 for reservation. Both need the route bit. |
| 7 | Maximum receive time in seconds, 1 through 8 inclusive. |
| 8 | Address length in bytes, 2 through 39. |
| 9–47 | IP address text followed by zero padding. |
| 48–79 | Full HMAC-SHA256 tag over bytes 0 through 47. |

The destination and operation come only from the authenticated claim.
The shared key lets any verifier issue tokens. This is not a public-key
signature. There is no wall-clock expiration or protection against reuse.
The two monotonic clock samples bound the accepted receive interval, not
the time a blocking read may take. Equality at the limit is allowed.

| Longest matching prefix | Route | Required bit |
| --- | --- | --- |
| `192.0.2.0/24` | A4 | 1 |
| `192.0.2.128/25` | B4 | 2 |
| `2001:db8::/32` | A6 | 4 |
| `2001:db8:1::/48` | B6 | 8 |

The host routes `192.0.2.255/32` and `2001:db8:1::/128` always deny access.
There is no fallback to a broader prefix if the chosen route denies access.
Invalid addresses and addresses outside the table also fail closed.

## Effects and failures

`Policy.decide` runs without I/O. It takes a key, the request bytes,
elapsed nanoseconds and a writable `Receipt`. A true return means the
receipt is ready. Check `receipt.allowed` for the decision. Ignore the
receipt on a false return.

The 102-byte `Trace` ring holds three
34-byte events without overwriting any. Each carries a sequence number,
stage, router ID, elapsed time and two-byte decision. Only those two bytes
and LF from each stage go to standard error. The key, token and destination
never appear in the receipt.

`PolicyService.serve` uses the `Console` and `Clock` effects. It retries short
transfers and writes the receipt before the response. It exits with status 0
only for a fully written approval. Denial or a detected failure returns 1.
Bad key length, short or extra input, read errors and failed or regressing
clocks produce neither stream. A write error can leave a prefix on the
failing stream. An incomplete receipt prevents any response.

Every application function declares a stack limit, a step limit and
`(heap 0)`. These are compiler resource bounds, not limits on kernel memory
or elapsed time. The proof checks cover predicates, size constraints and
loop invariants. Replay checks the combined behavior of the handlers and
the policy.

## Replay without Linux I/O

```sh
router=examples/policy_router
build/blade_rel build --nonfunc --invariants --std "$router/replay.blade" \
  "$router/logic.blade" "$router/service.blade" -o build/router-replay
build/blade_rel verify build/router-replay
build/router-replay
```

Replay exits silently with status 0. Its matrix covers 1,152 schedules:
four route decisions, chunk sizes 1 through 16 and 18 cases per pair.
The in-memory handlers inject clock failures, rollback, read and write
errors, partial transfers, truncation, trailing data and bad tags. They
also combine a late request with output or receipt failure. Each case
checks the exit status, clock calls, bytes consumed, both output prefixes
and untouched bytes around the buffers. Additional checks cover a stalled
reader, a wrong key, changes to every header byte and authenticated claims
that must be rejected.
