# Audit an append-only Merkle log

This example checks two claims before advancing a checkpoint. A leaf at a
particular index belongs to the proposed tree, and that tree preserves the
entire previous tree as a prefix. Both tree heads must have valid Ed25519
signatures under the pinned public key. The size and timestamp must both
increase strictly. The verifier needs neither the signing key nor the log.

## Try the Linux adapter

Run `./bootstrap.sh build` from the repository root. The following test
fixture advances from three leaves to seven and proves inclusion of the
single byte `e` at index 4. **All keys here are public test fixtures only.**
[Replay](replay.blade) uses the public test seed with consecutive bytes
`a0` through `bf`. Never use that key for a real log.

```sh
log=examples/merkle_log
build/blade_rel build --nonfunc --invariants --std "$log/linux.blade" \
  "$log/logic.blade" "$log/service.blade" -o build/log-audit
build/blade_rel verify build/log-audit
base64 -d >build/log.anchor <<'ANCHOR'
T9CZzNR9eJPf6ewkQU7LDZtUICMqrTDZHEZb4zy+ZcRNTEcxA/8AAAAAAAAANmQuc8JUCrEh46a/
lUWwokmCzYMOsT080Z3jzmwCHsFsBC7QTRP5Luod2rkIs7SAMgxy2CRsea2jELgMXHV+Nm1LgiO8
YnLt6n3cp6yQptLn9I/R7x7ZMZdPZILe7DIJ
ANCHOR
base64 -d >build/log.event <<'EVENT'
TUxHMQcAAQAAAAAAAErhkZOfVI2ZNHQLiN6ixcuJu4hw/EUFzXnexrv6runLY/wwaPXfH2/12t09
YycXlyZpnujM1F7OBMEIqqyMTiWKzRtspPaYzIVQ0fnV2rxNo0KuejRhOLpRZdbQz41XAwQBAwRl
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAPWgbTxSk3CJxRt8bBzBlIzNxVgTKLLrtXjo
zKZqe1IhWusZboNZgjG0XGHz4MWg/aSbDU+GpttfiTqszPUU+pkzN2o71j6Zk3CKhN3+bCiuWLg1
Bd0f7XEb2STsWmI58Fl/yzEoLTRlTCANNBj8pXBcZI6/Mm7HPY3e8RhB+HbY0HDcW42prqfcD1rU
wp2JllIABZyaDOyjq9XaJJLctx2xN5hf9IT7YA25MQfHewNlyA149bQp3tD9lzYdB3mZ6+KG0zkG
ZafNx1lFO+0LAM3tGELXV+Pmz+h99T2xd+cl
EVENT
build/log-audit 3<build/log.anchor <build/log.event >build/log.next
head -c 109 build/log.event | cmp - build/log.next
od -An -v -tx1 -N13 build/log.next
```

The 109-byte reply is the newly accepted signed tree head. Its first
13 bytes encode `MLG1`, size 7 and timestamp 256. Use that head as the
next checkpoint and resubmit the event. The adapter should now exit 1
without writing a reply.

```sh
{
  head -c 32 build/log.anchor
  cat build/log.next
} >build/log.advanced
if build/log-audit 3<build/log.advanced <build/log.event >build/log.denied; then
  exit 1
else
  test "$?" -eq 1
  test ! -s build/log.denied
fi
```

## Binary protocol

The [Linux adapter](linux.blade) reads one **anchor** from descriptor 3
and one **event** from standard input. Both must end at EOF. The anchor
contains the 32-byte pinned public key followed by the last accepted
109-byte signed tree head. All offsets and leaf indices start at zero.

A head consists of four ASCII bytes `MLG1`, a one-byte size (0–8), an
unsigned 64-bit little-endian timestamp, a 32-byte root and a 64-byte
Ed25519 signature over the first 45 bytes. The timestamp is a logical
clock chosen by the signer, not a check against wall time. This example
uses the RFC 6962 tree construction, not its wire or signature format.

The event is exactly 369 bytes. All unused bytes in each slot must be zero.

| Offset | Bytes | Contents |
| ---: | ---: | --- |
| 0 | 109 | Proposed signed tree head |
| 109 | 1 | Leaf index |
| 110 | 1 | Leaf length, 0–32 bytes |
| 111 | 1 | Number of inclusion hashes, 0–3 |
| 112 | 1 | Number of consistency hashes, 0–4 |
| 113 | 32 | Leaf slot |
| 145 | 96 | Inclusion hashes, bottom up |
| 241 | 128 | Consistency hashes, bottom up |

[Merkle.audit-event](logic.blade) overwrites its fixed reply buffer with
the proposed head on acceptance and zeros it on rejection. Its results
are 0 for malformed framing, 1 for acceptance, 2 for an invalid head or
signature, 3 for conflicting signed roots of the same size, 4 for a
repeated or smaller size, 5 for a stale timestamp, 6 for invalid inclusion
and 7 for invalid consistency. [MerkleService](service.blade) reads and
writes through effects. Only acceptance produces output. The adapter
exits 0 on complete success and 1 on rejection or I/O failure.

A supervisor must pin the key and initial head, serialize requests and
persist the new checkpoint atomically. Accept a reply only after reading
all 109 bytes and observing exit 0. A failed write can expose a prefix.
Restoring an old anchor defeats rollback protection. A verifier cannot
detect conflicting views that it never sees. Compare signed heads across
observers to expose those conflicts.

## Construct and replay the tree

Initialize `Tree.size` to zero, then use `extend` alone to append up to
eight leaves. The tree retains hashes, not leaf data. The empty root is
SHA-256 of the empty string. A leaf hashes `00` followed by the exact leaf
bytes. A parent hashes `01` followed by the left and right hashes. An
unpaired node moves up unchanged.

`prove` takes a tree, a historical size, an index, a prefix flag and a
`Path`. With the flag clear, the index selects a leaf. With it set, the
index is the previous tree size. Use previous size zero for just the root.
On success, `Path.used` counts **bytes** of proof, not hashes. Pass that
exact prefix of `Path.nodes` to `included` or `consistent`. A consistency
proof starts at the largest complete subtree ending at the prefix boundary.
If the prefix is itself complete, its root is already known. Otherwise the
proof supplies that subtree hash first.

```sh
log=examples/merkle_log
build/blade_rel build --nonfunc --invariants --std "$log/replay.blade" \
  "$log/logic.blade" "$log/service.blade" -o build/log-replay
build/blade_rel verify build/log-replay
build/log-replay
```

Replay exits silently with status 0. It checks all 81 inclusion and
consistency paths through size eight against an independently generated
SHA-256 digest of their transcript. To reconstruct it, use one-byte leaves
`a` through `h`. Visit sizes 0–8 in order. For each index from zero through
that size, record inclusion if the index is below the size, then record
consistency. Each record contains the root, one byte for the proof length
in bytes and the proof padded with zeros to 128 bytes.

Replay processes the same eight signed updates twice. It tests conflicting
views, rollback, corrupted hashes, invalid signatures and truncated proofs.
It also checks that an empty leaf and a single zero byte both fail to
match the signed membership fixture. The 512 schedules pair 32 cases
with 16 transfer sizes on the memory host.

Blade checks the pure logic and replay modules, zero heap and the declared
resource bounds. The postconditions and loop invariants cover local
properties such as framing limits and strict advancement. They do not
prove the protocol as a whole or the supervisor's persistence policy.
