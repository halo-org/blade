# Offline quorum approvals

Use `Quorum` to collect M approvals from N pinned Ed25519 keys, verify a
certificate or produce evidence of a double approval. A certificate holds
ordinary signatures, not shares of one signature. The verifier can identify
and check each signer separately. The roster holds at most four keys.

## Bundle and verify two approvals

Run the commands in order from the repository root after `./bootstrap.sh build`.
The CLI reads trusted policy on file descriptor 3 and one untrusted
frame on standard input. Both streams must end at the frame boundary.
Never take the policy from the presenter of a certificate.

The sample policy requires two of three signers to approve the SHA-256
imprint of `release-v1` without a newline. The votes arrive from slots 2
and 0. The bundler returns them in slot order. These keys are public test
fixtures. Do not use them to authorize real actions.

```sh
q=examples/quorum_sign
build/blade_rel build --nonfunc --invariants --std "$q/linux.blade" \
  "$q/logic.blade" "$q/service.blade" -o build/quorum
build/blade_rel verify build/quorum
base64 -d >build/quorum.policy <<'POLICY'
UVJTMQMCAAABAgMEBQYHCAcAAAABAAAAQgAAAAAAAIBDAAAAAAAAgAOhB7/zzhC+HXDdGOdLwJln
5NYwm6UNXx3chmQSVTG4JUO5L/EJVRFHatyDadtt3JM2ZaEZeN2hQE7hBmypVZ0prLrhQbzK8LIu
GpTTTQvHNh5SbQv+EsiXlLyTIpZt1wAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAQgAA
AAAAAIBRUFIxRDMiEQECAwQFBgcIBwAAAAEAAAABAAAAAAAAgBEiM0RVZneIGXZVbDBN88DyxN3W
NkPlcvl65z7N8Xj85eDU0+uE5WU=
POLICY
base64 -d >build/quorum.batch <<'BATCH'
UUJTMQIAAABRVlQxAQIAAF4QfB9L1c183gjaN0sMbxt3jv09d7xm1jQC5k2Kno9+BwAAAAEAAAAB
AAAAAAAAgBuXp1MPFwaRXND3SCkEJn3fUIGTj/baC5C/uRxiyqr8ELZ7XjVGp44mMZ9PnLgFpPz1
OZS2Adu/Fxk2V2GXfwze/PSvnCC4dCce6pM1wqUMxzYpA058oE755xDvHi5gB1FWVDEBAAAAXhB8
H0vVzXzeCNo3SwxvG3eO/T13vGbWNALmTYqej34HAAAAAQAAAAEAAAAAAACAG5enUw8XBpFc0PdI
KQQmfd9QgZOP9toLkL+5HGLKqvxLtwt89cmV7mbK12dyJyNcfGSUVdDA4nw57P1m66viyTQSOTn3
h9/PxQQWDWvWYG+E7rd0CIgqr3lqQSjO3aEG
BATCH
build/quorum 3<build/quorum.policy <build/quorum.batch >build/quorum.cert
test "$(wc -c <build/quorum.cert)" -eq 384
build/quorum 3<build/quorum.policy <build/quorum.cert >build/quorum.receipt
test "$(wc -c <build/quorum.receipt)" -eq 80
od -An -v -tx1 -N8 build/quorum.receipt
```

The 80-byte receipt starts with `51 4f 4b 31 02 00 00 00`, the tag `QOK1`
and the number of approvals. The receipt identifies the checked certificate.
It is not itself signed. Retain the certificate for independent verification.

Exit status 0 means success. Status 1 means rejection or I/O failure.
Invalid inputs produce no output. A failed write may leave a prefix.
Discard all output unless the process succeeds.

## Identify a double approval

Slot 0 also approved the imprint of `release-v2` at the same height.
Submit its two votes in either order to get the same evidence. The CLI
rejects evidence as input. It cannot stand in for a quorum certificate.

```sh
base64 -d >build/quorum.pair <<'PAIR'
UURCMQIAAABRVlQxAQAAAF4QfB9L1c183gjaN0sMbxt3jv09d7xm1jQC5k2Kno9+BwAAAAEAAAAB
AAAAAAAAgEnCaN8NBheTbnOMF9vmac1zVPUw1m5Kw2+jT4OJPRgprRiDJ4jTREIVd7AUf3bW6JG8
A+GSjmUC8tFKMIAFiLk42zjzik4PNgXTsBMCJ9TBCIOt8aLwq0wbUAE2pAWtBVFWVDEBAAAAXhB8
H0vVzXzeCNo3SwxvG3eO/T13vGbWNALmTYqej34HAAAAAQAAAAEAAAAAAACAG5enUw8XBpFc0PdI
KQQmfd9QgZOP9toLkL+5HGLKqvxLtwt89cmV7mbK12dyJyNcfGSUVdDA4nw57P1m66viyTQSOTn3
h9/PxQQWDWvWYG+E7rd0CIgqr3lqQSjO3aEG
PAIR
build/quorum 3<build/quorum.policy <build/quorum.pair >build/quorum.proof
test "$(wc -c <build/quorum.proof)" -eq 312
od -An -v -tx1 -N8 build/quorum.proof
if build/quorum 3<build/quorum.policy <build/quorum.proof >build/quorum.denied; then
  exit 1
else
  test "$?" -eq 1
  test ! -s build/quorum.denied
fi
```

Evidence starts with `51 45 56 31 02 00 00 00`. Use `verify-evidence` to
check both signatures and the order of the proposal hashes. Both votes
must approve distinct hashes under the same roster, epoch, height and
signer slot. One must match the expected proposal. Evidence proves a
conflict between signed commitments, not the contents of the other
proposal. The caller decides whether to sanction the signer.

## Supply trusted policy and votes

Provision one authenticated roster per domain and epoch. Check identities,
public keys and proof of possession before enrollment. `valid-roster`
checks the encoding, not enrollment. Assign one slot per independent signer.
Protect the roster, time source and expected proposal against rollback.
The host supplies the current time in the same units as the roster window.
The window gates signing and verification. It does not attest to when a
signature was made.

1. Call `make-proposal` with the roster, action, height, nonce, 32-byte
   document imprint and a 72-byte destination. Require `true`. Use a fresh
   nonce and a single height for all competing proposals in one decision.
   Independently check the action and exact document before signing.
2. Append the trusted time and proposal to the roster. Call `cast-vote`
   with this policy, the zero-based slot, `Approve` or `Veto`, a 32-byte
   seed and a 152-byte destination. The derived key must match the slot.
   Keep seeds out of the CLI. The caller controls key storage and erasure.
3. Record each signer's decision durably before releasing the vote. Do not
   approve another proposal at that height. `verify-vote` authenticates
   either decision. Check byte 4 for `Approve` before counting it.
4. Use `bundle` for an unordered batch and `verify-certificate` for a
   certificate. Every submitted vote must be a valid approval. Duplicates,
   vetoes and invalid extras reject the whole frame. An omitted veto cannot
   block an otherwise valid quorum. This is not a unanimity rule unless
   M equals N.
5. Atomically consume the expected height and nonce before acting on a
   verified certificate. Serialize competing updates. The core is stateless.
   Reusing the same policy allows the same certificate to verify again.

Except for `valid-roster`, `make-proposal` and `response-size`, compare the
result of each exported operation with `Ok` (1). Other values are errors,
including nonzero values. `Format` (0) covers invalid framing and lengths.
The remaining codes distinguish roster, time, signer, proposal, signature,
quorum and conflict failures. Rejected calls leave destinations untouched.

`process` dispatches the three CLI requests. `response-size` checks only
framing and returns the required output length or zero. Supply a disjoint
output slice of that exact size. The table shows each request and response.

| Input | Operation | Output |
| --- | --- | --- |
| `QBS1` unordered votes | `bundle` | `QCT1` certificate |
| `QCT1` certificate | `verify-certificate` | `QOK1` receipt |
| `QDB1` two votes | `equivocation` | `QEV1` evidence |

## Wire format

All integers are unsigned and little-endian. Offsets start at zero. Tags
are four ASCII bytes. Reserved bytes must be zero. All hashes are SHA-256
over the complete named record, including its tag.

| Record | Bytes | Fields in wire order |
| --- | ---: | --- |
| Roster | 168 | `QRS1`, N and M (one byte each), two reserved bytes, domain, epoch, start, expiry (8 each), four 32-byte public key slots |
| Proposal | 72 | `QPR1`, action (4), domain, epoch, height, nonce (8 each), document imprint (32) |
| Policy | 248 | Roster, trusted time (8), proposal |
| Vote | 152 | `QVT1`, decision (1 for approval, 2 for veto), slot (1), two reserved bytes, roster hash (32), epoch (8), height (8), proposal hash (32), signature (64) |
| Batch | 8 + 152 × K | `QBS1`, K (4), K votes |
| Certificate | 80 + 152 × K | `QCT1`, K (4), proposal, K approvals in increasing slot order |
| Receipt | 80 | `QOK1`, K (4), certificate hash (32), proposal hash (32), height (8) |
| Conflict request or evidence | 312 | `QDB1` or `QEV1`, 2 (4), two approvals. Evidence sorts by increasing proposal hash |

Require `1 ≤ M ≤ N ≤ 4` and `start ≤ time < expiry`. The first N keys
are nonzero and strictly increasing in unsigned byte order. Unused slots
are zero. Domain, epoch, action, height and nonce are nonzero. The proposal
must match the roster's domain and epoch. Each Ed25519 signature covers
exactly vote bytes 0 through 87. This binds the decision and slot to both
tagged records. A certificate requires `M ≤ K ≤ N`.

## Replay without I/O

```sh
q=examples/quorum_sign
build/blade_rel build --nonfunc --invariants --std "$q/replay.blade" \
  "$q/logic.blade" "$q/service.blade" -o build/quorum-replay
build/blade_rel verify build/quorum-replay
build/quorum-replay
```

Replay exits silently with status 0. The pure Blade replay checks canonical
vectors against an independent Ed25519 and SHA-256 transcript. It checks
every truncation and 7,552 single-bit changes to the policy, certificate
and evidence. The transcript hashes the rejection codes in byte order,
least significant bit first. The host simulation runs 512 schedules across
32 cases and 16 chunk sizes, including clock skew and failed writes.

The core, adapters and replay declare zero heap and bounded stack and steps.
The checked contracts cover scalar policy predicates, argument sizes,
loop bounds and exit codes. They do not prove the complete protocol or
host behavior. The transcript and fault tests exercise those paths.
