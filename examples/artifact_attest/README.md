# Check build provenance offline

ArtifactAttest admits a build only when a quorum of authorized signers
attests to the exact artifact and two approved materials. It hashes the
artifact, source and toolchain bytes itself. A root-signed policy pins
the builder, material digests, minimum provenance level and signer roster.
The caller supplies the root public key, minimum policy epoch and current
time on a separate trusted channel.

Use one signed claim to request admission. Supply two claims to check
for a conflict. The second form never grants admission, even when both
claims have valid signatures.

## Admit a fixture

Run the three shell blocks in order from the repository root after
[bootstrap](../../README.md). Descriptor 3 carries the trusted settings.
Standard input carries the untrusted bundle. Each input ends at EOF.
The fixtures use public test keys. Never trust them for real builds.

```sh
aa=examples/artifact_attest
build/blade_rel build --nonfunc --invariants --std "$aa/linux.blade" \
  "$aa/logic.blade" "$aa/service.blade" -o build/attest
build/blade_rel verify build/attest
base64 -d >build/attest.trust <<'TRUST'
QVRSMTtqJ7zOtqQtYqOo0CpvDXNlMhV3HeJDpjrASKGLWdopAAAACAAAAGSaNpQVUds/ktTvFVFg
vnyqdOObGV7uzxYTt2byECn3NQ==
TRUST
base64 -d >build/attest.bundle <<'BUNDLE'
QVRCMUFUUDEAAAAIYnVpbGQtd29ya2VyLTAwMwICAgAAAAAKiojj3XQJ8ZX9UtstPLpdcspnCb8d
lBIb83SIAbQPb1yBOXcOqH0XX1ajVGbDTH7My42KkbTuN6Jd9g9bj8mzlO1JKMYo0cLG6ukDOJBZ
lWEpWSc6XGP5NjbBRhSshzfRWhQJeBrFypQOYNlvOcNwOGHEwtJTPPPfalPv160wRKqFZUvMXfEr
ZhPgbKtrPQtW08CbTOb9tThzVbSl3Q06j6wYbyvsw6v8UKlBwWbF4PY8vUn8a7ieaZLYVkI8CtcH
mUw7QbEesH6Srepp/QMP5KLri/RXEjeB2gKbWwQ8egAQZXhhbXBsZSBhcnRpZmFjdAAAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAlzb3VyY2UgdjEAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAC2NvbXBpbGVy
IHYyAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAABB
VFMxkP7fZfkUg9iLQ+TOBj+UiL5Fz1K5oiaPegNQaP+HW0fj7DVlFpbQYQwNgKfCKPgPNIDzQgtV
3aWvcdBAq4RelGJ1aWxkLXdvcmtlci0wMDMCAAAAWgAAAGUBWhQJeBrFypQOYNlvOcNwOGHEwtJT
PPPfalPv160wRKoChWVLzF3xK2YT4Gyraz0LVtPAm0zm/bU4c1W0pd0NOo8CAT90dO5/DhhOReHo
8ACPn7ew3ZZAGkjkW1AfNp44nUpOPA9uk4nD45RkNcqXR9X54R1TS4qjpeyHl32zvKaOQgEDHEG8
gmEOWV8MjvF0td+Qo3mjneQYkGfZ0NGbMpshWIZr/FMyoKYIqDGP4Irto3+3Pnez52Cu3k59C8t+
Y1oaCwAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
AAAAAAAAAAAAAAAAz5N23H7mpPDdplxgVBVlbfDDkjcy4BRLOSdRSXvhNkA=
BUNDLE
build/attest 3<build/attest.trust <build/attest.bundle >build/attest.receipt
test "$(wc -c <build/attest.receipt)" -eq 132
od -An -v -tx1 -N4 build/attest.receipt
```

The 132-byte receipt starts with **41 54 41 31** (ATA1). Signers 1 and 3
meet the two-signature threshold. The policy revokes signer 2. Builder
`build-worker-003` attests at level 2 to `example artifact` built from
`source v1` and `compiler v2`. At time 100 the statement issued at 90
is exactly 10 seconds old, the maximum age. It expires at 101.

## Compare signed claims

Keep the bundle through its first claim and replace the checksum with a
second claim and a new checksum. The second claim reports level 3 at time
95 for the same artifact. Both pass the policy. The verifier refuses
admission and emits a 778-byte evidence record starting with
**41 54 58 31** (ATX1). Repeating the first claim instead yields
**41 54 44 31 00 00 00 0f** (ATD1, code 15).

```sh
head -c 810 build/attest.bundle >build/attest.pair
base64 -d >>build/attest.pair <<'SECOND'
QVRTMZD+32X5FIPYi0PkzgY/lIi+Rc9SuaImj3oDUGj/h1tH4+w1ZRaW0GEMDYCnwij4DzSA80IL
Vd2lr3HQQKuEXpRidWlsZC13b3JrZXItMDAzAwAAAF8AAABlAVoUCXgaxcqUDmDZbznDcDhhxMLS
Uzzz32pT79etMESqAoVlS8xd8StmE+Bsq2s9C1bTwJtM5v21OHNVtKXdDTqPAgE8rAcp+2Wba04M
Io7BlpUFQEnXnZuYjJELUbBhjlQ3jkfn4t1UdW1uMx884pEghyDwC689NDrwtZYxnKLBC2cLA9BI
lm4zpMVqsyoa6HQFe+TjZdLr8wuLp0F25+gRIn0FlTJJ1whCRbBGZysuyqwBSKBztCNDGil21oj8
5c/R4wgAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
AAAAAAAAAAAAAAAAAPEzcU3hnUcIOIQspLxNWQbW1vWPeqBhJ/Dli7YptQkJ
SECOND
if build/attest 3<build/attest.trust <build/attest.pair >build/attest.evidence; then
  exit 1
else
  test "$?" -eq 1
fi
test "$(wc -c <build/attest.evidence)" -eq 778
od -An -v -tx1 -N4 build/attest.evidence
head -c 810 build/attest.bundle >build/attest.duplicate
dd if=build/attest.bundle bs=1 skip=455 count=355 status=none >>build/attest.duplicate
base64 -d >>build/attest.duplicate <<'CHECKSUM'
woJ7odTbTpOArPfBiJGUUG2tJgWnCbmM+MfhGHMCRIg=
CHECKSUM
if build/attest 3<build/attest.trust <build/attest.duplicate >build/attest.denial; then
  exit 1
else
  test "$?" -eq 1
fi
test "$(wc -c <build/attest.denial)" -eq 8
od -An -v -tx1 build/attest.denial
```

## Interpret the result

Only exit status 0 and a complete ATA1 receipt authorize admission. Use
the exact artifact bytes that were checked. On status 1, a complete ATD1
record explains a denial and ATX1 reports a conflict. Invalid framing,
a bad input checksum or an input error produces no record. A write error
can leave a partial record. Stage output privately, check its tag and
length and discard incomplete output. Never use a partial receipt.

The command checks one bundle, keeps no history and performs no network
or clock reads. The caller must authenticate the trusted settings, supply
an accurate clock and prevent policy rollback by maintaining the epoch
floor. Input checksums detect corruption, not substitution. A quorum
attests to a build, but does not prove the builder ran the declared steps.
The fixed binary format models provenance checks. It does not parse SLSA
or in-toto documents or certify a SLSA level.

A conflict here means two different valid statements for the same subject
under one policy, even if only the timestamps differ. It is a reason for
review, not proof of misconduct. A single claim cannot establish that no
other claim exists. Keep the bundle and trusted settings to reproduce the
decision. Receipts and denials are local results, not new signatures.

## Inputs

Offsets start at zero in each record. Integers are unsigned and big-endian.
Times count seconds on the caller's clock. Tags are four ASCII bytes.
Every digest and checksum is SHA-256. There are no delimiters.

| Trusted settings offset | Bytes | Field |
| ---: | ---: | --- |
| 0 | 4 | ATR1 |
| 4 | 32 | Nonzero root Ed25519 public key |
| 36 | 4 | Minimum policy epoch |
| 40 | 4 | Current time |
| 44 | 32 | Checksum of the first 44 bytes |

| Bundle offset | Bytes | Field |
| ---: | ---: | --- |
| 0 | 4 | ATB1 |
| 4 | 256 | Signed policy |
| 260 | 65 | Artifact |
| 325 | 65 | Source |
| 390 | 65 | Toolchain |
| 455 | 355 | First claim |
| 810 | 355 | Second claim, only in a comparison |
| 810 or 1165 | 32 | Checksum of all preceding bundle bytes |

The trusted settings occupy 76 bytes. The bundle occupies 842 or 1197
bytes. Each 65-byte payload starts with a length from 1 to 64, followed
by that many data bytes and zero padding. Hash only the data bytes.

### Signed policy

| Policy offset | Bytes | Field |
| ---: | ---: | --- |
| 0 | 4 | ATP1 |
| 4 | 4 | Epoch at or above the trusted minimum |
| 8 | 16 | Nonzero opaque builder ID |
| 24 | 1 | Minimum level, 1 to 3 |
| 25 | 1 | Required signatures, 1 to 3 |
| 26 | 1 | Revocation mask, 0 to 7 |
| 27 | 1 | Reserved, zero |
| 28 | 4 | Positive maximum age |
| 32 | 96 | Three distinct nonzero Ed25519 public keys in ID order |
| 128 | 32 | Approved source digest |
| 160 | 32 | Approved toolchain digest, different from the source digest |
| 192 | 64 | Root Ed25519 signature over the first 192 bytes |

The policy ID hashes all 256 bytes, including the signature. Bit `i - 1`
of the mask revokes signer `i`. A policy can revoke enough keys to make
admission impossible. The verifier never reduces the threshold.

### Signed claim

| Claim offset | Bytes | Field |
| ---: | ---: | --- |
| 0 | 4 | ATS1 |
| 4 | 32 | Policy ID |
| 36 | 32 | Subject, the artifact digest |
| 68 | 16 | Policy builder ID |
| 84 | 1 | Level from the policy minimum to 3 |
| 85 | 4 | Issue time |
| 89 | 4 | Expiry time |
| 93 | 33 | Role byte 1 and source digest |
| 126 | 33 | Role byte 2 and toolchain digest |
| 159 | 1 | Signature count |
| 160 | 195 | Three 65-byte signature slots |

The statement consists of the first 159 bytes, including ATS1. Issue time
must be at or before the current time. Expiry must be strictly later.
Current time minus issue time must not exceed the maximum age. Both
material digests must match the corresponding payloads and policy entries.
Fixed role order and distinct policy digests exclude duplicates.

Each occupied slot holds a signer ID from 1 to 3 followed by a 64-byte
Ed25519 signature over the entire statement. IDs must increase strictly.
The count must meet the threshold and fit the three slots. Every declared
signature must verify under a nonrevoked key, including signatures beyond
the threshold. All unused slots must be zero.

## Pure API and output

Call `ArtifactAttest.verify-bundle` in [logic.blade](logic.blade) with
read-only trusted settings and bundle slices and a disjoint 778-byte
output slice. The return value is the number of bytes to consume:

| Bytes | Tag | Remaining fields in order |
| ---: | --- | --- |
| 0 | None | Bad framing, checksum, root key of all zeros or wrong output size. Output untouched. |
| 8 | ATD1 | Four-byte denial code |
| 132 | ATA1 | Subject, policy ID, statement digest and digest of the final 196 claim bytes |
| 778 | ATX1 | Subject, policy ID and both full claims in ascending byte order of their statements |

The last digest in ATA1 commits to the count and all three slots. ATX1
retains both sets of signatures and is independent of input order. The
verifier checks the policy and payloads first, then validates claims in
input order. It stops at the first failed check. Invalid claims cannot
produce conflict evidence.

| Code | Failed check | Code | Failed check |
| ---: | --- | ---: | --- |
| 1 | Root signature | 9 | Material roles or order |
| 2 | Policy fields, epoch or distinct material digests | 10 | Material approval or payload digest |
| 3 | Nonzero distinct signer keys | 11 | Signature count, threshold or unused slot padding |
| 4 | Payload length or padding | 12 | Signer ID range or order |
| 5 | Statement tag or policy ID | 13 | Signer revoked |
| 6 | Subject digest | 14 | Signature invalid |
| 7 | Builder or level | 15 | Equal statements in a comparison |
| 8 | Issue time, expiry or age | | |

## Replay and verification

[service.blade](service.blade) reads and writes through Trust and Console.
[linux.blade](linux.blade) binds those effects to file descriptors.
[replay.blade](replay.blade) runs the same service with MemHost.

```sh
aa=examples/artifact_attest
build/blade_rel build --nonfunc --invariants --std "$aa/replay.blade" \
  "$aa/logic.blade" "$aa/service.blade" -o build/attest-replay
build/blade_rel verify build/attest-replay
build/attest-replay
```

Replay exits silently with status 0. It runs 640 schedules across 40 cases
and 16 transfer widths. These include short reads and writes, injected
I/O failures, all 15 denial codes, clock boundaries, thresholds from 1 to
3 and both conflict orders. Signed negative fixtures include swapped
materials, a revoked signer and a statement older than the age limit.

Replay also checks 19,038 malformed inputs across the trusted settings,
single claim bundle and comparison bundle. It flips each of 16,920 bits,
tries all 2,115 proper prefixes and appends a byte to each input. Each
probe must leave the entire output buffer unchanged. Another 806 probes
flip the low bit of each byte between the single bundle's tag and checksum,
recompute the checksum and check the exact denial. Independent Python
fixtures use hashlib for SHA-256 and libsodium for Ed25519. Replay needs
only Blade.

All source functions have zero heap and checked stack and step bounds.
Local proofs cover lengths, ranges, comparisons and loop invariants.
The replay checks protocol behavior and cryptographic results against
fixtures. It is not a formal proof of the protocol or cryptography.
