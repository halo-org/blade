# Verify a software update offline

Should this client install `bin/tool`? The client pins a root, a clock,
minimum versions and an exact target path. A bundle supplies signed
metadata and the artifact itself. The verifier follows the chain from
root through timestamp, snapshot and targets to a delegated role. Only
an exact match gets a signed install receipt.

This binary example borrows ideas from The Update Framework (TUF). It
is not a TUF client. It does not parse TUF metadata, contact a repository,
persist state or install files. All keys in the walkthrough are public
test fixtures, including the report signing seed. Never use them outside
this example.

## Check one update

Run the blocks in order from the repository root on Linux after
`./bootstrap.sh build`. Use a POSIX shell and GNU coreutils. Keep the
**private client policy** on descriptor 3 separate from the untrusted
bundle on standard input. Both streams must end after one record.

```sh
d=examples/tuf_update
build/blade_rel build --nonfunc --invariants --std "$d/linux.blade" \
  "$d/logic.blade" "$d/service.blade" -o build/tuf-check
build/blade_rel verify build/tuf-check
base64 -d >build/tuf.policy <<'POLICY'
VVBEMQAAAGQAAAAFAAAACAAAAAwAAAAUAAAAAwIAAADrRTTVh5zzh92YIkEcim8faZkzB8OJiG3T
RWXpIYgCwBDTHmxl7Yu/dDqoXSSo0LluXEr1In/BUBjM6n52PkEm+jeFGNt0K3sxT9R49mqdKKCR
dbfYyDkMH7e9mK+43AYBH8DFXQLb/QpBkhoG20ebj7Krv48DeNduYTix+Ze0xGJpbi90b29sAAAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAA28DTGIJFaYxJjvfuGuceEE7My8OJSqsrZMxUeF5MN9ZYrJ2U
jaqaFTaK7r8y+3i0U+fuP+b+vyjwIxwR/6FEAX8BaRDAh+Ux4anOmr5DiQo=
POLICY
base64 -d >build/tuf.bundle <<'BUNDLE'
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
3ZyZJf45/U6o48O0wYoizK/ftM7nDQ==
BUNDLE
build/tuf-check 3<build/tuf.policy <build/tuf.bundle >build/tuf.receipt
test "$(wc -c <build/tuf.receipt)" -eq 224
od -An -tx1 -N8 build/tuf.receipt
```

The first eight bytes are `49 4e 53 31 01 00 00 08`. This is an `INS1`
receipt for an eight-byte artifact under the `bin/` delegation. Root
version 5 matches the pin. Each role has two signatures from a set of
three keys. At time 100 all five roles are current. They expire at 600.

## Distinguish a bad artifact from a fork

First change one artifact byte and replace the framing checksum. Leave
the signed metadata intact. Then pair the original timestamp with another
signed timestamp at version 9 that pins a different snapshot hash.

```sh
dd if=build/tuf.bundle bs=1 count=2028 status=none >build/tuf.blocked
base64 -d >>build/tuf.blocked <<'TAIL'
JBhapW632YUAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
AAAAAAAAAAAAAAAAAAAzZXTcilec7VAeKCoz1jxW+d8cHEE8xjqsAoeRu9c4+Q==
TAIL
if build/tuf-check 3<build/tuf.policy <build/tuf.blocked >build/tuf.denial; then
  exit 1
else
  test "$?" -eq 1
fi
od -An -tx1 build/tuf.denial
echo 'UEtHMQEAAAA=' | base64 -d >build/tuf.pair
dd if=build/tuf.bundle bs=1 skip=8 count=1048 status=none >>build/tuf.pair
base64 -d >>build/tuf.pair <<'PEER'
VElNMQAAAAkAAAJYAAAADbgnufs3YP+FuFBSidMKE46CHv9unQquW68+8Ho9FXrlAgECAIfMNFqV
E20kUPUbNMZDMHG8F1v840j9bUTKgElluqFa97vaSkIuZkOov9AWvMB6zuu6xpsr9zLytak9lklu
LwTfloQz1+7X+svzOk7zkfKPNVzdeGofsclu+VPsTRkbIackGvXHEm6PmqsgS3rYOcUMbQaCxgkI
xs3eDDenst4JAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAAA==
PEER
head -c 856 /dev/zero >>build/tuf.pair
echo 'R8Su70f8EOYjXn8CavYxKeZBfMMKF2vEGz37kEY52V8=' | base64 -d >>build/tuf.pair
if build/tuf-check 3<build/tuf.policy <build/tuf.pair >build/tuf.witness; then
  exit 1
else
  test "$?" -eq 2
fi
test "$(wc -c <build/tuf.witness)" -eq 224
od -An -tx1 -N8 build/tuf.witness
```

The first command reports `44 45 4e 31 00 00 00 15`, a denial with code
21. The pair produces `46 52 4b 31 01 00 00 00` at the start of a signed
witness. Reversing the pair leaves every witness byte unchanged.
**A witness never authorizes installation.**

## Replay without external I/O

```sh
d=examples/tuf_update
build/blade_rel build --nonfunc --invariants --std "$d/replay.blade" \
  "$d/logic.blade" "$d/service.blade" -o build/tuf-replay
build/blade_rel verify build/tuf-replay
build/tuf-replay
```

Replay exits silently with status 0. The memory host runs 2,606 schedules
including 124 policy and bundle scenarios, 2,462 truncated or extended
inputs and 20 short-transfer and fault cases. It checks status, input
positions and output bytes, including the visible prefix of an interrupted
write. Cases include rotation, repeated signing keys, expiry, rollback,
unrelated but signed metadata, terminating delegations and both kinds of
fork in both orders.

The pure core also checks 22,142 input edits. Every single-bit change
must give the exact policy or framing denial. Every proper prefix and a
one-byte extension of each input must leave the output untouched. The
same no-write rule applies to all 224 undersized output buffers.

## Use the verifier

[logic.blade](logic.blade) exports the pure function
`evaluate(setup, wire, out)`. Pass separate buffers of 272, 2,188 and
224 bytes. It returns the number of bytes written. Zero means a buffer
has the wrong size or signing failed. Eight means denial. Inspect the
tag to distinguish the two 224-byte reports.

[service.blade](service.blade) reads the policy before the bundle,
checks for EOF on each and retries short transfers. It rejects impossible
transfer counts and stops on a stalled write. [linux.blade](linux.blade)
maps `Trust` to descriptor 3 and `Console` to standard input and output.
[replay.blade](replay.blade) supplies both effects from memory.

| Exit | Output | Meaning |
| ---: | --- | --- |
| 0 | `INS1`, 224-byte receipt | Install authorized for this request |
| 1 | `DEN1`, 8 bytes | Denied, including malformed full-size records |
| 1 | Empty or incomplete | Wrong input length, I/O error or signing failure |
| 2 | `FRK1`, 224-byte witness | Conflicting signed metadata |

Discard partial output. A consumer must pin the report verification key
independently, verify the entire signature and check the tag, request
context and artifact before relying on a receipt. The test public key is
`c8c0aa99b447503ebc63e62d11a1f7eccc3e4b2ad99522cd1ac79a94e3f8c706`.

The caller supplies a reliable clock, fresh single-use request ID and
trusted state. After an accepted update, retain the accepted root body
hash, root key set and role versions together for the next check. Never
advance state on a denial or witness. The verifier cannot detect a stale
policy, a replayed request or a fork it never sees. Use a separate report
signing key and protect the policy. The process does not erase its stack.
Framing checksums detect corruption but do not authenticate either input.

All four modules declare zero heap. The strict builds check resource
bounds, loop invariants and local contracts such as length conditions,
version floors and expiry comparisons. They do not prove the end-to-end
update policy or the cryptographic algorithms. The replay checks concrete
signed examples and exact results.

## Binary profile

Offsets are decimal and relative to the enclosing record. Integers are
unsigned and big-endian. Versions, times, lengths and denial codes use
four bytes unless noted. All hashes are SHA-256. All signatures use
Ed25519. Unused slots and padding must be zero.

### Client policy, 272 bytes

| Offset | Bytes | Value |
| ---: | ---: | --- |
| 0 | 4 | `UPD1` |
| 4 | 4 | Nonzero current time in seconds |
| 8 | 20 | Root version, then timestamp, snapshot, targets and delegated version floors |
| 28 | 100 | Pinned root key set |
| 128 | 32 | Nonzero hash of the pinned root body |
| 160 | 32 | Requested path |
| 192 | 16 | Nonzero request ID |
| 208 | 32 | Nonzero private seed for signing reports |
| 240 | 32 | Hash of the first 240 bytes |

The root version must be positive. Other floors may be zero. Every
supplied role version must be positive and at least its floor. Each
role must expire strictly after the policy time.

### Bundle, 2,188 bytes

Bytes 0 to 3 hold `PKG1`. Byte 4 selects installation (0), timestamp
pair (1) or snapshot pair (2). Bytes 5 to 7 are zero. A signed root
starts at 8. The payload starts at 812 and occupies 1,344 bytes. The
last 32 bytes hold the hash of the first 2,156 bytes.

Each role body starts with a four-byte tag, version and expiry. Each
signature covers the entire body including its tag and padding. A normal
role appends one signature block. The root appends two.

- A **key set** is a threshold byte from 1 to 3, three zeros and three
  distinct nonzero 32-byte public keys. IDs 1, 2 and 3 refer to the keys
  in this order within that set.
- A **signature block** holds a count byte, three one-byte key IDs and
  three 64-byte signature slots. Active IDs must increase strictly. The
  count must reach the threshold and cannot exceed three. Every active
  signature must verify, even above the threshold.
- A **pin** holds a positive child version and a nonzero hash of the
  complete signed child record. The version must meet the child's floor.
  An installation must match both fields exactly.

The 412-byte `ROT1` root body contains key sets for root, timestamp,
snapshot and targets at offsets 12, 112, 212 and 312. The first block
at 412 must satisfy the root key set in this body. At the pinned version,
the body hash and root key set must match the policy and the second
block at 608 must be zero. For a change from version `N` to `N + 1`,
the second block must also satisfy the **old** root key set over the
same new body. No larger jump is allowed.

### Installation payload

| Offset | Bytes | Record and fields after the 12-byte body header |
| ---: | ---: | --- |
| 0 | 244 | `TIM1` timestamp, snapshot pin |
| 244 | 280 | `SNP1` snapshot, targets pin and delegated pin |
| 524 | 412 | `TGT1` targets, terminating byte (0 or 1), three zeros, directory prefix, delegated key set and fallback descriptor |
| 936 | 276 | `DLG1` delegated role, target descriptor |
| 1212 | 132 | Artifact length and 128-byte padded data slot, no header or signature |

A descriptor contains a 32-byte path, length from 1 to 128 and nonzero
hash of the unpadded artifact. Paths and directory prefixes use 32-byte
ASCII slots, zero-padded unless full. Separate nonempty components with
`/`. Components allow lowercase letters, digits, hyphen, underscore and
dot, but cannot start with dot. Only a directory prefix ends in `/`.
There is no decoding, normalization or wildcard matching.

The delegated target must be inside the prefix, even for a fallback
request. The verifier checks both roles and descriptors, then prefers an
exact delegated match. If the request lies under the prefix but misses
the delegated target, a terminating delegation stops the search.
Otherwise the request must match the fallback path exactly. The selected
length and hash must both match the supplied artifact.

### Pair payload

The payload contains two consecutive timestamps or two consecutive
snapshots followed by zeros. Both must pass signature, time, version and
pin checks under the same verified root. They must have the same role
version and differ in at least one corresponding child hash. Different
expiry times, signer sets or child versions alone do not qualify. This
mode checks evidence about the two signed statements. It has no child
records or artifact to verify.

### Signed reports

Both reports append a 64-byte signature at offset 160 over the first
160 bytes. The policy context excludes the signing seed and checksum.
The witness sorts the two complete signed record hashes in increasing
byte order rather than including an order-dependent bundle hash.

| Offset | Bytes | `INS1` | `FRK1` |
| ---: | ---: | --- | --- |
| 0 | 4 | `INS1` | `FRK1` |
| 4 | 1 | Fallback (0) or delegated (1) | Pair mode (1 or 2) |
| 5 | 1 | Root rotated (1) or unchanged (0) | Same |
| 6 | 2 | Artifact length | Zero |
| 8 | 8 | Policy time and accepted root version | Same |
| 16 | 16 | Timestamp, snapshot, targets and delegated versions | Conflicting role version and 12 zeros |
| 32 | 32 | Hash of first 208 policy bytes | Same |
| 64 | 32 | Hash of accepted root body | Same |
| 96 | 32 | Artifact hash | Lower record hash |
| 128 | 32 | Bundle checksum | Higher record hash |

### Denials

`DEN1` is unsigned and followed by a four-byte code. The verifier stops
at the first failure. It checks policy, framing and root before the
payload. For installation it follows pins from timestamp to snapshot to
both target roles before checking the path and artifact.

| Code | Cause |
| ---: | --- |
| 1 | Invalid policy, including its checksum |
| 2 | Bundle tag, mode, reserved bytes or checksum |
| 3 | Malformed role, zero version, signature order, flag or padding |
| 4 | Invalid key set or key ID |
| 5 | Repeated signer ID |
| 6 | Signature count below threshold or above three |
| 7 | Invalid signature |
| 8 | Invalid rotation step or old-root approval |
| 9 | Expired role |
| 10 | Role or pin below its version floor |
| 11, 12 | Snapshot version or hash mismatch, respectively |
| 13, 14 | Targets version or hash mismatch |
| 15, 16 | Delegated version or hash mismatch |
| 17 | Invalid path, descriptor or delegated target outside prefix |
| 18 | Terminating delegation stopped the search |
| 19 | Requested path absent |
| 20 | Invalid or mismatched artifact length |
| 21 | Artifact hash mismatch |
| 22 | Pair without a qualifying fork |
| 23 | Zero child version or hash in a pin |
| 24 | Same-version root key set or body differs from the pin |
