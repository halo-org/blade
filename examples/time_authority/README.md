# Offline timestamp authority

Use `Timestamp` to sign a SHA-256 document imprint or check its inclusion
in a sequence of one to four Ed25519 tokens. Each token binds a policy,
nonce, serial, epoch and the previous token's hash. The verifier starts
from a trusted checkpoint and checks every token, even those after the
requested one. It emits a receipt only after checking the final checkpoint.

The protocol uses the request and imprint model of RFC 3161, not its wire
format. It does not parse ASN.1, perform certificate discovery or obtain
the time. A timestamp attests to an imprint, not authorship or ownership.

## Verify a timestamp

Run from the repository root after `./bootstrap.sh build`. The CLI reads
trusted policy on file descriptor 3 and the untrusted log on standard
input. It has no signing key. The example requests the second token and
pins a key change at serial 3. The sample keys are public test fixtures.

```sh
tsa=examples/time_authority
build/blade_rel build --nonfunc --invariants --std "$tsa/linux.blade" \
  "$tsa/logic.blade" "$tsa/service.blade" -o build/time-check
build/blade_rel verify build/time-check
base64 -d >build/time.policy <<'POLICY'
VFNDMUQzIhEAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
AAAAAAAAAAOhB7/zzhC+HXDdGOdLwJln5NYwm6UNXx3chmQSVTG4Kay64UG8yvCyLhqU000LxzYe
Um0L/hLIl5S8kyKWbdcDAAAAAAAAAFRTUTFEMyIRAgAAAAEAAABVgou+5jJesAK6k1ztUv8f7NR2
wPFFUDFYO4SGXOQjtCAgICAgICAggICAgICAgIA=
POLICY
base64 -d >build/time.log <<'LOG'
VFNMMQQAAABUU1QxRDMiEQEAAAABAAAAVon8QRZ0R04wx1vgA5HWwivoRjWKfdO68Fwoj2bghksB
AAAAAAAAAB8gICAgICAgAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAACvL0BxmJwGKblc
m9OV5YQ0NyvpJ6wiL0bhH11MS1gQEWduAH9J+CGkUZRbY95ccm+CvttD9FGngdr0G7oALdcAVFNU
MUQzIhECAAAAAQAAAFWCi77mMl6wArqTXO1S/x/s1HbA8UVQMVg7hIZc5CO0AgAAAAAAAAAgICAg
ICAgIOQl38yL/9dF/IAwYhHQedBNPwtUahdN/Upd8BOlB8l358Foc7rU2XAPZBYKwCrc0gTNokFJ
c5VtdxLEg2QIejVLiA6UNdxeoO+Qgd+rGrAGLacdpFIH3YnjNBQy/8SfB1RTVDFEMyIRAwAAAAEA
AAALGsuc1fsHXK3RjlG6J8Mtk88OmtNJnOZ/rzxYwmO0oQMAAAAAAAAA/////////39jZmCkyITk
V/TqNBSxSsTkW2KNGxltI3UYKWV4hiJwJKTKe8QagOQxS/zDkUzjRSjGnzVJfkkkdZlreMe50ba+
IkcEGac8EE3xzntplPm4bNQqCjeP9wmeZq7CxWtPpQpUU1QxRDMiEQQAAAABAAAAuE6kj6rPE6H4
/xL3SDZZ6U+1q92OfolAIFcMeGMM2YEEAAAAAAAAAICAgICAgICACRIB9RlmcrB0vIHjYq9Aexml
lCcpzzOeXRjBWdq28e6GTeiDvVm9j/RSn+pZB5L0RzYJLpOXKaLpsXLJVjbpIp7570JwLtB1zgmW
UFyIN6pM210WcBlWXiRutpRLKBcGVFNDMUQzIhEEAAAAAAAAAICAgICAgICABAAAAAEAAAA50ZuV
LNROEIKIvkOSnJbSfyZ2K5YMa2fwdMWt9IUeTw==
LOG
build/time-check 3<build/time.policy <build/time.log >build/time.receipt
test "$(wc -c <build/time.receipt)" -eq 128
od -An -v -tx1 -N16 build/time.receipt
```

The 128-byte receipt starts with `54 53 52 31`, policy `0x11223344` and
nonce `0x100000002`. Both inputs must end exactly at the frame boundary.
Exit status 0 means success. Status 1 means rejection or I/O failure.
Rejection produces no output. A failed write may leave a prefix, so
ignore all output unless the process succeeds.

## Reject a replay

Replace the starting checkpoint with the one just accepted. The old
request nonce and log no longer extend that checkpoint.

```sh
cp build/time.policy build/time.next
dd if=build/time.receipt of=build/time.next bs=1 skip=64 count=64 conv=notrunc status=none
if build/time-check 3<build/time.next <build/time.log >build/time.denied; then
  exit 1
else
  test "$?" -eq 1
  test ! -s build/time.denied
fi
```

Use a separate log and nonce sequence per policy. The host must keep the
checkpoint and signer configuration in trusted, rollback-resistant storage.
Serialize issuance and durably commit the new token and checkpoint together
before releasing them. For verification, compare the starting checkpoint
and atomically advance it before acting on a receipt. Retaining only a
checkpoint supplied by the presenter does not prevent replay. A disconnected
verifier cannot discover an omitted suffix or a fork without a trusted
newer checkpoint.

## Issue a token

`make-request` accepts a nonzero policy ID, a nonzero nonce, a 32-byte
imprint and a 48-byte destination. Compute SHA-256 over the exact document
bytes. Use a strictly increasing nonce, not a random challenge. Check its
boolean return value before submitting the request.

`issue` takes the 136-byte trusted state described below, a 32-byte
Ed25519 seed, the request, an epoch and a 224-byte destination. The host
supplies a trusted monotonic clock in a common time scale. Wait for the
next tick rather than reuse an epoch. The signer checks the derived public
key against the configured key for the next serial. On success the first
160 output bytes are the token. Replace the state's first 64 bytes with
the remaining checkpoint. Never reuse the public fixture seeds or trust
a key from the untrusted input. The caller manages key protection and
erasure. The CLI only verifies.

`verify-inclusion` takes a 200-byte trusted policy, a log and a 128-byte
destination. It checks the exact request, including the nonce and imprint.
The requested token must fall within the inclusive freshness interval.
Other tokens may precede the lower bound but none may be in the future.
The returned receipt is a local result, not a signed credential.

Both operations leave the destination unchanged on failure. Use distinct
input and output storage. Compare the returned code with `Ok` explicitly:
**only 1 is success**. The CLI maps this to process status 0.

| Code | Meaning |
| --- | --- |
| 0 `Format` | Wrong size, frame tag or count |
| 1 `Ok` | Complete result available |
| 2 `Policy` | Invalid trusted state, rotation or policy mismatch |
| 3 `Nonce` | Zero, repeated or decreasing nonce |
| 4 `Serial` | Serial gap, replay or exhaustion |
| 5 `BadTime` | Non-increasing epoch, future token or inverted interval |
| 6 `Link` | Previous hash mismatch |
| 7 `Signature` | Token signature rejected by the pinned key |
| 8 `Key` | Signing failure or signer mismatch |
| 9 `Missing` | Requested imprint and nonce not found |
| 10 `Stale` | Requested token predates the freshness floor |
| 11 `Tip` | Final checkpoint mismatch |

## Binary layout

All offsets and lengths are in bytes. Integers are unsigned little-endian.
Tags are four ASCII bytes. Policies and counts are 32-bit integers.
Serials, epochs and nonces are 64-bit integers. None may wrap.

| Offset | Request (48) | Token (160) | Receipt (128) |
| --- | --- | --- | --- |
| 0 | `TSQ1` | `TST1` | `TSR1` |
| 4 | Policy | Policy | Policy |
| 8 | Nonce | Nonce | Nonce |
| 16 | Imprint | Imprint | Imprint |
| 48 | | Serial | Matched serial |
| 56 | | Epoch | Matched epoch |
| 64 | | Previous hash (32) | Final checkpoint (64) |
| 96 | | Ed25519 signature (64) over bytes 0 through 95 | |

* **Checkpoint (64).** `TSC1` at 0, policy at 4, serial at 8, epoch at 16,
  nonce at 24 and SHA-256 of the complete signed token at 32. At genesis
  zero bytes 8 through 63. The first serial is 1. Each serial advances by
  one. Nonces and epochs must increase strictly.
* **Trusted state (136).** Checkpoint at 0, initial Ed25519 public key at
  64, replacement public key at 96 and first replacement serial at 128.
  Use distinct nonzero 32-byte keys and a cutover of at least 2. To disable
  rotation, zero bytes 96 through 135. Distribute changes out of band.
* **Trusted policy (200).** Trusted state at 0, expected request at 136,
  earliest acceptable epoch at 184 and current epoch at 192.
* **Log (72 + 160 × count).** `TSL1` at 0, count from 1 to 4 at 4, then
  the contiguous signed tokens at 8 and the terminal checkpoint. Each
  token names the hash from the preceding checkpoint. For a longer log,
  verify successive batches from the last committed checkpoint.

## Replay and test vectors

```sh
tsa=examples/time_authority
build/blade_rel build --nonfunc --invariants --std "$tsa/replay.blade" \
  "$tsa/logic.blade" "$tsa/service.blade" -o build/time-replay
build/blade_rel verify build/time-replay
build/time-replay
```

Replay exits silently with status 0 on success. It checks all four prefix
lengths, advances the checkpoint one token at a time and tests failed
issuance without modifying output. `MemHost` runs 512 schedules: 32 cases
at chunk sizes 1 through 16, with complementary trusted read sizes. They
cover clock skew, rotation, partial output, transport faults and refusals.

An independent Node.js implementation generated the Ed25519 signatures
and SHA-256 vectors embedded in `replay.blade`. The initial and replacement
seeds are consecutive bytes starting at 0 and 32. Token `i` has nonce
`0x100000000 + i` and hashes the ASCII string `audit-i` with `i` replaced by
its decimal serial. The four synthetic epochs are `0x202020202020201f`,
`0x2020202020202020`, `0x7fffffffffffffff` and `0x8080808080808080`.

The 1,370-byte transcript concatenates the trusted policy, four-token
log and receipt. Ten negative rows follow, each a 32-byte SHA-256 of a
modified log and a one-byte rejection code. The first eight use newly
signed tokens: clock rollback, nonce replay, serial gap, chain splice,
old and premature replacement keys, future time and policy substitution.
The last two change a signature and the terminal checkpoint. The transcript
SHA-256 is `05a8220f685b6437f040da53aa667078358cb1a21d690be195ca0a4120e8e2f9`.

The compiler checks declared contracts, loop invariants and static resource
bounds. These checks do not prove the cryptographic primitives, the host's
clock or its persistence guarantees.
