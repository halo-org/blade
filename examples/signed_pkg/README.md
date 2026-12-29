# Verify a signed package

The verifier requires two approvals for the same manifest. The publisher
signs it with Ed25519. A separate issuer grants installation for one
product and channel. The verifier checks the SHA-512 digest of the payload
and refuses any version at or below the trusted floor. It returns a
receipt. It does not install the package or persist the floor.

## Try the Linux adapter

Run `./bootstrap.sh build` from the repository root. The following base64
blocks contain a trusted test setup and an independently signed request.
The test seeds in [replay.blade](replay.blade) are public. Never trust
these keys for a real release.

```sh
pkg=examples/signed_pkg
build/blade_rel build --nonfunc --invariants --std "$pkg/linux.blade" \
  "$pkg/logic.blade" "$pkg/service.blade" -o build/signed-pkg
build/blade_rel verify build/signed-pkg
base64 -d >build/pkg.setup <<'SETUP'
IBLLkMpg6OXY2vZuInLSIz4EhtVX6MZhQe2JIBd9frci/Cl3kvC2/8C/z9t+2wwKoU4CWjZewONC
6G44Kct0tv//AAAHAkAI
SETUP
base64 -d >build/pkg.request <<'REQUEST'
UEtHMQcCAQAAAAEAEAAAADFXfi6Fu0K4i5c4Q3Un2CvohgC8IzcqZMHa6HnFbiyzlIyD7wg0P/AS
KXacG8Ipt4JXa4aPqkL3ul1gHb33HfH7HHGMxKKlKUBnourVXpAHofvNt5rhN3GTPgbf9ysIvr3I
EVvDq0kwHTDK/dEU+yGi+TjPLU7aX8pRllvbSGwOQmxhZGUgcGFja2FnZSB2MQAAAAAAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAEFRY0FBQUFBQUFBQUFBQUFBQUFB
QUFELy8vLy8vLy8vL3dJQUFBQUFBQUFBQVFBQUFBQUFBQUJRQUZCTFJ6RUhBZ0VBQUFBQkFCQUFB
QUF4VjM0dWhidEN1SXVYT0VOMUo5Z3I2SVlBdkNNM0ttVEIydWg1eFc0c3M1U01nKzhJTkQvd0Vp
bDJuQnZDS2JlQ1YydUdqNnBDOTdwZFlCMjk5eDN4QUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFB
QUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFB
QUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFB
QUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFB
QUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBRCsyb0Q2ZjNyek52OGFudXBxb05L
ZTZZdXRZYTllUGduYXFadUluSGR3NkJneGFkVVpyRWN4UnltQTlHTlBtK040NWR5OXpwbEFCWDBh
UUtqUS8wUUE=
REQUEST
build/signed-pkg 3<build/pkg.setup <build/pkg.request >build/pkg.receipt
od -An -v -tx1 build/pkg.receipt
```

The 72-byte receipt starts with `00 00 01 00 07 02 10 00`. This approves
version 65536 of product 7 on channel 2, with 16 bytes of binary payload.
The remaining 64 bytes are its digest. Now replace the old floor of 65535
with the approved version and send the same request again. Expect status 1
and no receipt.

```sh
{
  head -c 64 build/pkg.setup
  head -c 4 build/pkg.receipt
  tail -c 4 build/pkg.setup
} >build/pkg.next
if build/signed-pkg 3<build/pkg.next <build/pkg.request >build/pkg.denied; then
  exit 1
else
  test "$?" -eq 1
  test ! -s build/pkg.denied
fi
```

## Wire format

Both inputs must end at EOF. Offsets start at zero. Integers use unsigned
little-endian encoding.

**Trusted setup on descriptor 3** (72 bytes): the publisher and issuer
public keys, 32 bytes each and distinct, then the four-byte version floor.
The last four bytes are product (1–63), channel (1–3), payload limit
(1–64 bytes) and read deadline (1–8 seconds).

**Request on standard input** (692 bytes):

| Offset | Bytes | Meaning |
| ---: | ---: | --- |
| 0 | 4 | ASCII `PKG1` |
| 4 | 4 | Product, channel, install right 1, format (0 binary or 1 UTF-8) |
| 8 | 4 | Version, strictly greater than the floor. No wrap at 4294967295 |
| 12 | 4 | Payload length from 1 through the limit and three zero bytes |
| 16 | 64 | SHA-512 of the payload without padding |
| 80 | 64 | Publisher's Ed25519 signature over bytes 0–79 |
| 144 | 64 | Payload followed by zero padding |
| 208 | 484 | Base64 [capability token](../../src/std/encoding/token.blade) |

The token must target `[product, channel, 1]` and carry exactly the 80-byte
manifest. It is valid from issuance through, but not including, expiration.
Use the host's monotonic nanosecond clock for both timestamps. The demo
uses zero and the maximum unsigned 64-bit value. The adapter samples time
before reading either stream and again after reading the package. It checks
the token at the second sample and accepts elapsed time up to the deadline.
A clock error or backward step fails. The deadline cannot interrupt a
blocked read.

## Commit and replay

[PkgService.verify-update](service.blade) takes a configured policy,
a trace ring, the two trusted keys, the request, both times and a receipt
buffer. Reuse the policy for successive requests. [Pkg.commit](logic.blade)
trusts the service's decision and checks the version again. It records
approval before updating the floor and receipt. Failure leaves both
unchanged. The ring records the previous floor as virtual time, a decision
code (1 approve or 2 deny), actor zero and no payload. Denials are best
effort. A full non-overwriting ring blocks approval until drained.

[PkgLinux](linux.blade) handles one request with a fresh two-event ring.
Only this adapter binds effects to OS descriptors and the clock. A trusted
supervisor must serialize updates for each product and channel, provide the
current floor and atomically persist the new floor with the approved
package. Supplying a stale setup defeats rollback protection. Require a
complete receipt and exit status 0. A failed write can expose a prefix.

```sh
pkg=examples/signed_pkg
build/blade_rel build --nonfunc --invariants --std "$pkg/replay.blade" \
  "$pkg/logic.blade" "$pkg/service.blade" -o build/pkg-replay
build/blade_rel verify build/pkg-replay
build/pkg-replay
```

Replay exits silently with status 0. Its 960 schedules pair 16 transfer
sizes with 60 cases covering short and failed I/O, clock boundaries,
tampering, expired and misdirected grants, signed malformed packages and
rollback. Five boundary cases at the same transfer sizes bring the total
to 1,040. They test empty frames on each input, truncated and corrupted
signatures and a write that stops one byte short of a complete receipt.
A separate sequence checks trace exhaustion, recovery and the terminal
version.

Blade checks `(pure)` on the domain logic and on the replay, which handles
the service's effects in memory. The service itself requires Console,
Clock and Provision. Replay signs variants using separate buffers so the
compiler can check disjoint accesses. All application functions declare
zero heap. Local proofs and exact budget tests do not prove the whole
protocol or the supervisor's persistence guarantees.
