# Secret keeper

Seal a 32-byte secret, open its authenticated envelope once, or rotate a tenant's
encryption key. Each invocation accepts one command. A trusted supervisor must
record the state change **before** the service releases any payload.

## Try the offline transcript

Run these commands in order from the repository root after running
`./bootstrap.sh build`. The samples contain a public test key. They use a
prewritten acknowledgment and known snapshots to demonstrate one transcript.
**Do not use those shortcuts, the sample key or these files for real secrets.**

Seal the sample. The first four output bytes are `53 4b 45 31` (`SKE1`).

```sh
umask 077
sk=examples/secret_keeper
build/blade_rel build --nonfunc --invariants --std "$sk/linux.blade" \
  "$sk/logic.blade" "$sk/cipher.blade" "$sk/service.blade" -o build/keeper
build/blade_rel verify build/keeper
base64 -d >build/seal.policy <<'POLICY_VECTOR'
AQIDBAUGBwgJCgsMDQ4PEBESExQVFhcYGRobHB0eHyBEMyIRiHdmVQgHBgUEAwIB8N68mnhWNBIA
AAAAAAAAAAAAAAAAAAAA/gAAAAEAAAD/AAAAAQAAAAcAAAAAAAAAGDcp4atejRCh4aOTV5k2nYWI
9n9W2utu2uuaLouabTU=
POLICY_VECTOR
base64 -d >build/seal.request <<'REQUEST_VECTOR'
U0tRMUQzIhGId2ZVIAAAAAgHBgUEAwIB8N68mnhWNBIBAAAAAAAAAP8AAAABAAAAOwEAAAEAAAAA
8eLTxLWml4h5altMPS4fEAHy49TFtqeYiXprXE0+L1j9FgzI3VoBn4lJBLFsHrG+EZsEosoIoqGD
Wswz0czn
REQUEST_VECTOR
printf '\001' >build/ack
build/keeper 3<build/seal.policy 4>build/seal.receipt 5<build/ack \
  <build/seal.request >build/envelope
test "$(wc -c <build/seal.receipt)" -eq 160
test "$(wc -c <build/envelope)" -eq 104
od -An -v -tx1 -N16 build/envelope
```

Open the envelope with the next snapshot. The first 32 bytes must match the
original secret. With the consumed snapshot, the same envelope must produce
neither output nor a new receipt.

```sh
base64 -d >build/open.policy <<'OPEN_POLICY'
AQIDBAUGBwgJCgsMDQ4PEBESExQVFhcYGRobHB0eHyBEMyIRiHdmVQgHBgUEAwIB8N68mnhWNBIB
AAAAAAAAAAAAAAAAAAAA/wAAAAEAAAAAAQAAAQAAAAcAAAAAAAAAOCuPnPI6dgPOyTKnSjHp8fax
5/+otrg5dm31og1gaVM=
OPEN_POLICY
base64 -d >build/consumed.policy <<'ROTATE_POLICY'
AQIDBAUGBwgJCgsMDQ4PEBESExQVFhcYGRobHB0eHyBEMyIRiHdmVQgHBgUEAwIB8N68mnhWNBIB
AAAAAAAAAAEAAAAAAAAAAAEAAAEAAAABAQAAAQAAAAcAAAAAAAAA+/44O6uRtMV8CRfabZz+MBmJ
87ZQ+4OLDojGSmXQiIA=
ROTATE_POLICY
build/keeper 3<build/open.policy 4>build/open.receipt 5<build/ack \
  <build/envelope >build/result
test "$(wc -c <build/result)" -eq 104
dd if=build/seal.request bs=1 skip=56 count=32 status=none >build/expected
cmp -n 32 build/expected build/result
if build/keeper 3<build/consumed.policy 4>build/refusal 5<build/ack \
  <build/envelope >build/denied; then
  exit 1
else
  test "$?" -eq 1
  test ! -s build/denied
  test ! -s build/refusal
fi
```

Run the in-memory tests. Replay exits silently with status 0.

```sh
sk=examples/secret_keeper
build/blade_rel build --nonfunc --invariants --std "$sk/replay.blade" \
  "$sk/logic.blade" "$sk/cipher.blade" "$sk/service.blade" -o build/keeper-replay
build/blade_rel verify build/keeper-replay
build/keeper-replay
```

## Supervise a transaction

Use private, dedicated pipes. Keep the policy, commands, payloads and audit
channel inside the trust boundary. The supervisor authenticates the caller and
chooses the allowed operations for one tenant and purpose. The vault does not
authenticate an OS user or protect plaintext while in transit to the supervisor.

1. Acquire exclusive ownership of the current checkpoint. Provision a unique,
   random 32-byte root per security domain. Supply a fresh policy on fd 3,
   then close that stream. Read the time from a trusted source. Never accept a
   caller-supplied clock, root, policy or checkpoint.
2. Send one command on stdin and close it. The service rejects trailing bytes.
3. Read the complete 160-byte receipt on fd 4. Use `Keeper.advance` with the
   same policy to authenticate the receipt and obtain the new 40-byte state.
   Check the operation and record digest against the transaction when the
   corresponding envelope or rotation is available. Atomically compare and
   replace the old state in durable storage and append the receipt. Reject a
   mismatch. Use the new state at bytes 40 through 79 of the next policy.
4. Only after that commit, send the byte `01` on fd 5. Any other value, EOF or
   error prevents release. Drain stdout and accept it only on exit 0 with all
   104 bytes. Exit 1 includes policy, authentication and I/O failures. There is
   no diagnostic output containing secrets.

Never run two issuers on the same state. A receipt is a proposed transition,
not evidence that the supervisor committed it. Never roll back after a broken
pipe or lost acknowledgment. Reconcile an uncertain commit before proceeding.
If you cannot rule out reuse of a seal counter, retire that key. Replaying an
old **trusted** snapshot defeats replay protection. The CLI has no persistent
storage and does not provide rollback resistance on its own.

## Wire format

Sizes and offsets are in bytes. Integers are unsigned little-endian. Tags and
hashes are raw bytes. All record lengths are exact.

The private policy is 128 bytes. `Keeper.issue-policy` accepts the first 96
bytes and appends a 32-byte HMAC-SHA256 tag in domain `SKP1`. That tag detects
corruption, not substitution by someone who controls fd 3.

| Offset | Size | Policy field |
| ---: | ---: | --- |
| 0 | 32 | Nonzero root key |
| 32 | 8 | Nonzero tenant and purpose, two u32s |
| 40 | 16 | Nonzero epoch and key ID, two u64s |
| 56 | 16 | Highest issued and opened counters, two u64s |
| 72 | 16 | Last committed time and current time, two u64s in the same units |
| 88 | 8 | Rights mask: seal 1, open 2, rotate 4. Other bits must be zero. |
| 96 | 32 | Policy tag over bytes 0 through 95 |

Start the counters at zero. The opened counter cannot exceed the issued
counter. Current time must not precede the last committed time.

Each command starts with a 56-byte header. Bytes 0 through 3 are the ASCII
magic. The next three u32s are tenant, purpose and body size. Five u64s follow:
epoch, key ID, counter, valid-from time and exclusive expiry. The tenant,
purpose, epoch and key ID must match the policy. The trusted time must be
within the validity interval.

| Magic | Total | Body at offset 56 | Authentication | Successful stdout |
| --- | ---: | --- | --- | --- |
| `SKQ1` | 120 | 32-byte secret | 32-byte HMAC over the header and body | Sealed `SKE1` envelope |
| `SKE1` | 104 | 32-byte ciphertext | 16-byte ChaCha20-Poly1305 tag | Secret and 72 zero bytes |
| `SKR1` | 104 | Next epoch and key ID, two u64s | 32-byte HMAC over the header and body | 104 zero bytes |

Use HKDF-SHA256 with the root as input key material, ASCII salt
`blade/secret-keeper/v1` and 28 bytes of info: the four-byte record magic
followed by policy bytes 32 through 55. Use the full 32-byte output as the
key for that domain. HMACs are not truncated. The envelope retains the request
header except for the magic. Its entire header is AEAD associated data. The
12-byte nonce is four zero bytes followed by the eight counter bytes.

- Seal requires the next issued counter, with no wrap.
- Open requires a counter above the opened counter and at most the issued
  counter. Opening a later envelope also retires any earlier unopened ones.
- Rotate requires the current issued counter and authenticates under the old
  scope. The epoch must advance by exactly one without wrapping and the key ID
  must increase. Both counters reset to zero under the new subkeys. Retired
  envelopes cannot be opened. Rotation derives new keys from the same root.
  It does not give forward secrecy or repair a compromised root.

The receipt contains `SKA1`, the action as a u32, the previous policy bytes
32 through 79, the new 40-byte state, and the SHA-256 digest of the envelope
or rotation record. A full `SKA1` HMAC under the **old** scope covers these
128 bytes. The receipt contains no plaintext or root key.

## API and checks

`KeeperCipher.transact` takes the policy, command and a disjoint 264-byte
output. On success it writes the receipt followed by the payload. On rejection
it leaves the output untouched. Codes are 0 for format, 1 for success, 2 for
policy, 3 for epoch or key ID, 4 for counter, 5 for time, 6 for authentication,
7 for invalid rotation and 8 for invalid configuration. Framing and policy
checks precede authentication. Expose only the coarse CLI status to clients.

[Keeper](logic.blade) is the compiler-checked pure core for policy, counters,
key derivation and receipts. Its low-level `plan` and `receipt` helpers are
for trusted code only. A plan is provisional until AEAD succeeds. Use
[the cipher adapter](cipher.blade) for complete transactions. It calls the
standard library without I/O. The purity checker cannot establish disjointness
of ChaCha20's working slice, so the adapter and replay are outside the
annotated pure closure. [The service](service.blade) checks a public stream
vector before reading input and uses effects for all transport. Only
[the Linux entry point](linux.blade) invokes the OS.

[Replay](replay.blade) uses fixed vectors generated independently with Node's
crypto library. No external runtime is needed. It checks exact outputs across
a rotation, high counters, policy errors, every one-bit change and truncation
of the sample commands, receipts and policy, and digests of the per-bit denial
codes. Its 768 schedules combine 48 cases with 16 chunk sizes, including clock
skew, partial writes, read failures, failed commits and missing acknowledgments.
The resource checks cover zero heap and one-under stack and step budgets.
The contracts prove local predicates and bounds, not cryptographic security,
secure erasure of every temporary or durable storage behavior.
