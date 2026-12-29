# Offline certificate authority

Use `Authority` to issue Ed25519 certificates and certificate revocation
lists (CRLs) without I/O. The verifier accepts one path from a pinned root
to a leaf, with zero, one or two intermediate authorities. The CLI only
verifies. It takes trusted policy on file descriptor 3 and an untrusted
chain on standard input. It never accepts a clock, trust anchor or minimum
CRL sequence from the chain.

This is a fixed binary protocol, not X.509, DER or TLS. A successful check
binds a subject to a public key. It does not establish that the presenter
holds the private key. Require a separate proof of possession if needed.

## Verify a grant

Run from the repository root after `./bootstrap.sh build`. The sample
policy trusts issuer 10 at epoch 50 and requires capability 1 for subject
40. The chain contains a self-signed root, its CRL and a leaf. The keys
are public test fixtures. Never deploy them.

```sh
ca=examples/cert_authority
build/blade_rel build --nonfunc --invariants --std "$ca/linux.blade" \
  "$ca/logic.blade" "$ca/service.blade" -o build/cert-check
build/blade_rel verify build/cert-check
base64 -d >build/cert.policy <<'POLICY'
A6EHv/POEL4dcN0Y50vAmWfk1jCbpQ1fHdyGZBJVMbgyAAAAKAAAAAEAAAACAAAACgAAAGUAAAAH
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
POLICY
base64 -d >build/cert.chain <<'CHAIN'
QkNBMQIAAABDUlQxZQAAAAoAAAAKAAAABQAAAJYAAAACAAAADwAAAAOhB7/zzhC+HXDdGOdLwJln
5NYwm6UNXx3chmQSVTG4NYTd1K4eij1pJZK+WjGLVi2uJsTQzr5CGgZ0LiD3N9SQRtZqmZhfTUtD
uXYndM397IRwxX2+KIsE1lCsOQUhBkNSTDEKAAAAZQAAAAcAAAAeAAAAZAAAAAMAAAACAAAABAAA
AFoAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAADMeS2CRBgZtPxxxA5D5kmigQgOnz0dkpN9yzrb
9nm4vJydGB68BjOkM8ZmvIdqDxBS9lpq+TdPfxDwOkH6PDsAQ1JUMWgAAAAKAAAAKAAAAAgAAACT
AAAAAAAAAAEAAAAXRVO0Vt3fxpCOyrHBAf5qsh4rqgYXeVt9Q6Y0gpk/1bwU2Dp5OdN/zHeStyyw
Jyl7Z8xfJF91nmUejp+YlWQoPsK7uwcpXyRg23hWijtncwpNlfMlZpDtsmMbyZvJQgs=
CHAIN
build/cert-check 3<build/cert.policy <build/cert.chain >build/cert.receipt
test "$(wc -c <build/cert.receipt)" -eq 64
od -An -v -tx1 -N16 build/cert.receipt
```

The 64-byte receipt starts with `43 41 50 31`, then subject 40, serial
104 and rights 1 as little-endian words. Both inputs must end at the exact
frame boundary. The CLI exits with status 0 on success and 1 on rejection
or I/O failure. It publishes nothing on rejection. A failed write can
leave a prefix, so discard output unless the process succeeds.

## Reject stale revocation data

Advance the root's minimum CRL sequence from 7 to 8. Even though the
signature still verifies and the list has not expired, the old chain can
no longer authorize the leaf.

```sh
cp build/cert.policy build/cert.new
printf '\010' | dd of=build/cert.new bs=1 seek=56 conv=notrunc status=none
if build/cert-check 3<build/cert.new <build/cert.chain >build/cert.denied; then
  exit 1
else
  test "$?" -eq 1
  test ! -s build/cert.denied
fi
```

The verifier is stateless. Use a trusted monotonic epoch. Persist the
highest accepted sequence for each issuer identity and certificate serial
before acting on the receipt. Serialize this check and update with other
readers. A disconnected verifier cannot discover a newer revocation until
its policy advances or the old list expires. Never reuse a serial for a
new certificate from the same issuer. Treat root replacement and any
change to the expected authorities as trusted policy updates.

## Issue certificates and lists

`issue` takes the issuer's 32-byte Ed25519 seed, its 128-byte certificate,
a reference to a `Grant`, the subject's 32-byte public key and a 128-byte
output buffer. Pass an empty issuer certificate only for a self-signed
root. `issue-list` takes the seed, issuer certificate, a slice of revoked
serials, previous and new sequence numbers, first and last epochs and a
128-byte output buffer. Sequence numbers must increase without wrapping.
Use zero as the previous number for a first list.

Both functions check the local grant or list and the signing key. They do
not authenticate the issuer's chain, allocate serials, track earlier lists
or securely erase secrets. The issuer must do that separately. Keep seeds
out of the verifier and use fresh, validated Ed25519 keys. Publish a full
list, not a delta, including every outstanding revocation. If nine entries
are not enough, do not silently drop an old revocation.

## Wire contract

Offsets are in bytes. All numbers are unsigned 32-bit little-endian words.
Epochs use the caller's time scale and both endpoints are inclusive. A
signed record consists of a 64-byte payload followed by a 64-byte Ed25519
signature over exactly that payload. The root signs itself. Every other
certificate is signed by its immediate issuer. Each issuer signs its own
CRL.

| Offset | Certificate payload | CRL payload |
| --- | --- | --- |
| 0 | `CRT1` | `CRL1` |
| 4 | Nonzero serial | Issuer subject |
| 8 | Issuer subject | Issuer certificate serial |
| 12 | Nonzero subject | Nonzero sequence |
| 16 | First epoch | First epoch |
| 20 | Last epoch | Last epoch |
| 24 | Remaining CA depth, 0 to 2 | Entry count, 0 to 9 |
| 28 | Rights | Strictly increasing nonzero serials, then zero padding to byte 64 |
| 32 | Subject public key, 32 bytes | Continuation of serial slots |

Rights are a nonempty mask. Bits 0 to 2 name application capabilities.
Bit 3 permits signing certificates and CRLs. No other bits are allowed.
A child cannot expand its parent's rights or validity window. A child CA
must have strictly less remaining depth than its parent. A leaf must have
depth zero and no signing bit. Subjects and public keys must be distinct
along the path. Each list must be valid within its issuer's window, current
at the policy epoch and free of the next certificate's serial.

* **Policy, 84 bytes.** Root public key at 0. Epoch, required leaf subject,
  required nonempty application rights and certificate count at 32, 36,
  40 and 44. Three slots at 48, 60 and 72 each hold an issuer subject,
  certificate serial and nonzero minimum CRL sequence in root-first order.
  Zero unused slots.
* **Chain, 392, 648 or 904 bytes.** `BCA1` and certificate count at 0 and
  4. Certificate `i` starts at `8 + 256*i`. Each non-leaf certificate is
  followed immediately by its CRL. The leaf ends the frame.
* **Receipt, 64 bytes.** `CAP1` at 0. Leaf subject, serial, granted rights
  and last valid epoch at 4, 8, 12 and 16. The earliest of the leaf and
  list expirations limits the grant. Accepted CRL sequences start at 20
  with unused slots zeroed. The leaf key starts at 32. `verify-path` takes
  policy, chain and receipt buffers. It leaves the receipt unchanged on
  failure. A receipt is not a signed credential.

## Replay the service

```sh
ca=examples/cert_authority
build/blade_rel build --nonfunc --invariants --std "$ca/replay.blade" \
  "$ca/logic.blade" "$ca/service.blade" -o build/cert-replay
build/blade_rel verify build/cert-replay
build/cert-replay
```

Replay exits silently with status 0 on success. It generates five chains,
checks signed but invalid delegations and CRLs, and exercises 512 schedules
through the same service with `MemHost`. Each of 32 cases runs at 16 chunk
sizes with complementary policy reads. Cases include stale lists after a
partition, revocation, key rotation and partial output.

The transcript concatenates policy, chain and successful receipt for each
row, in order. The first three paths use zero, one and two intermediates.
The fourth revokes leaf 104 and has no receipt. The fifth keeps the
revocation and uses leaf 105 with a different key. The test seeds are 32
consecutive bytes starting at 0, 32, 64, 96 and 128 for the root, the two
intermediates and the old and new leaves. An independent Node.js Ed25519
implementation signed and verified the records. Its 4,428-byte transcript
has SHA-256 digest
`9bc8d695aa1cf2a29ac1a62af65a5a9b9259a66bd2431f8b2ccdebe4a2c61a75`.

The compiler checks the declared contracts, loop invariants and resource
bounds. Those checks are not a proof of the cryptographic implementation
or of the caller's policy and storage assumptions.
