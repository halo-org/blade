# Verify a key directory update

KeyTransparency checks a newly logged account key against a trusted
checkpoint. The operator signs a tree head with Ed25519. A SHA-256 path
proves that the key belongs to that head. A separate witness proves that
the new tree preserves the checkpoint's entire prefix. Neither proof alone
is sufficient.

A second request compares two signed heads from different observers. If
both are valid for the same domain, epoch and size but have different
roots, the reply records both signatures as evidence of a split view.

## Check an account

Run the three blocks in order from the repository root after
[bootstrap](../../README.md). Give the trusted policy to descriptor 3 and
the untrusted request to standard input. In this fixture the policy pins
five entries. The request appends four entries and asks about index 7.

```sh
kt=examples/key_transparency
build/blade_rel build --nonfunc --invariants --std "$kt/linux.blade" \
  "$kt/logic.blade" "$kt/service.blade" -o build/kt
build/blade_rel verify build/kt
base64 -d >build/kt.policy <<'POLICY'
S1RQMXsBp+8uNUPVU7c8Epf1Cc/HHyYqH5UYFs1doHhTdiVXZGlyZWN0b3J5LW9uZS12MXRhcmdl
dC0wMDAwMDAwMDEAAAAoAAAACQAAAMgAAAAnAAAABQAAAGSvXsU/EhE4xQqOvjIqHxFW7zuvxyKG
eY/8ZwpaPvkYLIP4ykB0rWvszpUhhDmBzTeYMJ+X5RrF1vKnRVxRmHY2
POLICY
base64 -d >build/kt.query <<'QUERY'
S1RJMUtUSDFkaXJlY3Rvcnktb25lLXYxAAAAKgAAAAkAAAB4Q+ZKx83QndnC5V/JU9eIII+V0gTm
EwyHlSuF6NoChKGUo1s23jVt6PDMofUeToSaty1Zuuii45gdpDBNDTSrPtcDyWHcBjVzNpIvJsIL
76b8mZJplE00GQcxMxFuu6QLB7suTEsL0mwUT1bUBQQTcAzhqBFLM7x27ahy6PzYIQNLVEwxZGly
ZWN0b3J5LW9uZS12MXRhcmdldC0wMDAwMDAwMDEAAAAqAAAACQEAegDS0NdYABUaAso4d/pkQlzX
mOkbn4349YC4cxfmj+YHpyJJuQ2cql2G4ocAvaukEgMaeIVcQQyIV31LUdJ+5mqYg3NfjxKQlqXY
ikRGwNGBBnYSjBIV++W7JBRYHtT38WiB6dduXMN6AzW9rjVsjFyz6L89pKg37rBJdNx/xedycUyY
X6yNslOR9MtdfwHpZzPOogg2MslmNenRPap/LUY5IDFuuT4MDF+pGh2secwEujoLuboLNUuK/XdY
uTKD/7HnKGN7HJPs+T7bPm5/dpI9bEgUYIRXPJQg3UYoC1gwnqqcHKrJm3tbISqp7Ky0fgTYpMFG
x5HKNCIqBZvQNUpQ0j6BG+NyxxvptO+bfQ1USlVj4nwcp0yxjoD3JBDujcKWPgjgXAJiQq5i/3Qw
GpErSlB+jAJz5Eyk9FjH8HruaIHp125cw3oDNb2uNWyMXLPovz2kqDfusEl03H/F53K47xaStUrj
G69nqLP2dt1Egsk6AGd9UyDRqjeyHQDV0KciSbkNnKpdhuKHAL2rpBIDGniFXEEMiFd9S1HSfuZq
i9okB0QOUsVZS7ZDU3JoxcNMRW807YnGJtQthRC4GAs=
QUERY
build/kt 3<build/kt.policy <build/kt.query >build/kt.receipt
test "$(wc -c <build/kt.receipt)" -eq 242
od -An -v -tx1 -N4 build/kt.receipt
```

The 242-byte receipt starts with **4b 54 41 31** (KTA1). It identifies an
active Ed25519 key at version 9, epoch 42. Never install a key from a
KTV1 receipt. That tag marks a revocation.

## Compare observations

Extract the signed head from the receipt. Pair it with another observer's
head, then try comparing the first head with itself. Only the first pair
produces a 324-byte evidence record. Its tag is **4b 54 58 31** (KTX1).

```sh
dd if=build/kt.receipt bs=1 skip=4 count=160 status=none >build/kt.head
base64 -d >build/kt.other <<'OTHER'
S1RIMWRpcmVjdG9yeS1vbmUtdjEAAAAqAAAACQAAAHkKOag+QxNPoMzKdo3/RMGjHR9uH1vsOe2F
9csTKByR4R68qMitLzTCdtNf/ZnrDsT/SZ0eMzJ643TV82qWe8qWYVI/dk915ZgbinjqDc0SMD0S
1hdh0ha2qErzHmyVjQgt1vqP5T1cQAfsv+zb9LUMwKz5O6G4g8Thi5ekCdgLFA==
OTHER
{ printf KTF1; cat build/kt.head build/kt.other; } >build/kt.pair
build/kt 3<build/kt.policy <build/kt.pair >build/kt.evidence
test "$(wc -c <build/kt.evidence)" -eq 324
od -An -v -tx1 -N4 build/kt.evidence
{ printf KTF1; cat build/kt.head build/kt.head; } >build/kt.same
if build/kt 3<build/kt.policy <build/kt.same >build/kt.refused; then
  exit 1
else
  test "$?" -eq 1
  test ! -s build/kt.refused
fi
```

## Trust and publication

The caller must authenticate the policy, supply a trusted current time
and prevent rollback of saved state. A policy checksum catches corruption,
not substitution. The verifier reads one complete record ending at EOF
from each input. It writes nothing on input or validation failure. The
command exits with 0 on success and 1 on failure. A transport failure
can leave a partial write. Stage the output privately and discard it on
any nonzero exit.

After an update, atomically persist the accepted epoch, size, timestamp
and root with the account's version and revocation state. Copy bytes
24–67 of the receipt to policy offsets 80–123. Raise the minimum version
as required, refresh the clock and recompute the policy checksum. Serialize
updates against that checkpoint. A fork receipt is evidence, not a choice
between heads. Do not advance the checkpoint from it.

This is an append log, not a proof of account uniqueness or of the absence
of later entries. A query covers one new binding at the signed epoch.
The caller must decide which versions and transitions to authorize. Other
new bindings remain opaque hashes. Authentication covers the algorithm,
revocation flag and nonzero key bytes. It does not establish possession or
suitability for a particular cryptographic operation. Check the key with
the consuming algorithm before use.

## Wire format

Offsets start at zero. All integers are unsigned and big-endian. Tags are
four ASCII bytes. Domain and account IDs are opaque 16-byte strings. Times
are seconds on the caller's clock. Each input must have exactly its stated
length. There are no optional fields or delimiters.

| Policy offset | Bytes | Field |
| --- | ---: | --- |
| 0 | 4 | KTP1 |
| 4 | 32 | Trusted operator Ed25519 public key |
| 36 | 16 | Domain |
| 52 | 16 | Account |
| 68 | 4 | Minimum epoch |
| 72 | 4 | Minimum key version |
| 76 | 4 | Current time |
| 80 | 12 | Previous epoch, size and timestamp, four bytes each |
| 92 | 32 | Previous root |
| 124 | 32 | SHA-256 of the first 124 bytes |

| Signed head offset | Bytes | Field |
| --- | ---: | --- |
| 0 | 4 | KTH1 |
| 4 | 16 | Domain |
| 20 | 12 | Epoch, size and timestamp, four bytes each |
| 32 | 32 | Tree root |
| 64 | 64 | Operator signature over bytes 0–63 |
| 128 | 32 | Head ID, SHA-256 of bytes 0–127 |

The head ID identifies the exact signed record. It is not a substitute
for checking the signature. Each head must match the trusted domain and
meet the minimum epoch. Size is 1–256. Epoch, size and time must not
regress from the checkpoint. Future timestamps are invalid.

**KTF1** carries two 160-byte heads. Both must pass these checks and
signature verification. Equal epochs and sizes with distinct roots yield
**KTX1** followed by those heads in ascending byte order of the roots.
This order makes the evidence independent of gossip order. Neither head
needs an extension witness to establish that the operator signed conflicting
roots. Failure to produce evidence does not prove a consistent view.

**KTI1** requires strictly greater epoch, size and timestamp. The request
can grow the tree by one to eight entries. This bounds the work and lets
the verifier check each appended hash without storing the tree.

| Request offset | Bytes | Field |
| --- | ---: | --- |
| 0 | 4 | KTI1 |
| 4 | 160 | Signed head |
| 164 | 4 | KTL1, start of the 78-byte binding |
| 168 | 16 | Domain |
| 184 | 16 | Account |
| 200 | 4 | Epoch of the signed head |
| 204 | 4 | Nonzero version at or above the policy minimum |
| 208 | 1 | Algorithm, 1 Ed25519 or 2 X25519 |
| 209 | 1 | State, 0 active or 1 revoked |
| 210 | 32 | Account public key |
| 242 | 1 | Index in the newly appended range |
| 243 | 256 | Eight 32-byte sibling hashes from leaf to root |
| 499 | variable | Extension witness |

The response replaces KTI1 with **KTA1** or **KTV1** and keeps bytes
4–241. This receipt reports the local decision. It is not a new signature.
Keep the request if another verifier needs the proofs.

### Reconstruct both roots

The tree has 256 slots. Hash the entire KTL1 binding for a populated leaf.
The empty leaf is SHA-256 of KTE1. To hash a parent, hash KTN1 followed by
the left and right hashes. For inclusion, bit 0 of the index selects the
leaf's side, zero for left. Use the next higher bit at each level. The
result must match the signed root.

For a prefix of size *p*, each set bit *h* of *p* accounts for a complete
subtree of 2^h leaves. These subtrees form the frontier. The witness lists
their hashes in increasing height, starting with the rightmost subtree.
Then it lists the new leaf hashes in increasing index order, omitting the
queried leaf. The empty leaf hash cannot stand for an appended entry.
If the size increases by *k*, the witness occupies exactly
32 × (popcount(*p*) + *k* − 1) bytes. The maximum request is 947 bytes.

Folding the frontier with empty subtrees must reproduce the trusted root.
For size zero this is the all-empty tree. Insert the new hashes in order,
using the computed binding hash at its index. Each insertion joins the
occupied lower levels until it reaches a free level. The remaining levels
combine the frontier and empty padding. The final root must match the
signed root independently of the inclusion path. A full tree admits no
further insertions.

## Pure API and checks

Call `verify-directory` with disjoint policy, request and 324-byte output
slices. It returns the number of published bytes, 242 or 324. Errors
leave the output untouched. Codes identify the first failed check:

| Code | Check | Code | Check |
| ---: | --- | ---: | --- |
| 1 | Framing or capacity | 8 | Account, binding epoch or zero key |
| 2 | Policy | 9 | Version, algorithm or state |
| 3 | Domain | 10 | Inclusion path |
| 4 | Epoch | 11 | Checkpoint root |
| 5 | Timestamp | 12 | Extended root |
| 6 | Size, batch or index | 13 | Operator signature |
| 7 | Head ID | 14 | No conflicting pair |

```sh
kt=examples/key_transparency
build/blade_rel build --nonfunc --invariants --std "$kt/replay.blade" \
  "$kt/logic.blade" "$kt/service.blade" -o build/kt-replay
build/blade_rel verify build/kt-replay
build/kt-replay
```

Replay exits silently with status 0. The memory host runs 512 schedules
covering short reads and writes, faults, clock boundaries and both gossip
orders. The policy, active update, revocation and fork fixtures exercise
1,702 proper truncations and 13,616 single-bit changes. For each byte,
replay records the truncation code followed by the codes for bits 0–7.
It compares SHA-256 of each code sequence with an independent Node oracle
using Ed25519 and SHA-256. The replay itself needs only Blade. Tests also
recompute head IDs after signature changes and supply a signed replacement
prefix with a valid inclusion path.

All source functions have zero heap and checked stack and step limits.
Local proofs cover bounds, loop counters, field ranges and comparison
rules. The transcripts check the cryptographic results and full protocol
behavior. Those results are not formal cryptographic proofs.
