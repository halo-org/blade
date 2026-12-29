# Fence storage writes with signed leases

A lease grants one owner exclusive use of a resource until a logical
deadline. Signing the grant alone cannot stop a paused client from
writing after another client takes over. The storage guard checks the
exact grant against the current lock table and accepts its fencing token
at most once. It returns a new checkpoint, not a storage operation.

## Acquire a lease and use it once

Run `./bootstrap.sh build` from the repository root. This fixture grants
resource 1 to owner 7 at tick 100 with token 1. It expires at tick 108.
**All fixed keys and seeds are test fixtures only.** The three 32-byte
seeds contain consecutive bytes starting at hex `10`, `40` and `70`.
Do not use these keys outside the example.

```sh
lease=examples/lease_lock
build/blade_rel build --nonfunc --invariants --std "$lease/linux.blade" \
  "$lease/logic.blade" "$lease/service.blade" -o build/lease
build/blade_rel verify build/lease
base64 -d >build/lease.anchor <<'ANCHOR'
d3bocLkzVPKgskwj8qNsxOgOIjIYwbl5Jv3QGDlqK5slQ7kv8QlVEUdq3INp223ckzZloRl43aFA
TuEGbKlVnRzlakjIL/mRYqFLxURhJnTl1h+5MX5l1AVXgP28tNw1AQAAAAAAAAAAAAAAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAZAAAAAAB
ANCHOR
base64 -d >build/lease.grant <<'GRANT'
TFNFMQEBBwgBAAAAZAAAAAEAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
ApHsPmOQM33l6T2OiKqvS17nhm5kYTpn7xZ1dyzbE4fOvo4G1KdC9yTxiqI9fUOSSxCr3kwB2fV2
Zh0aVvsIiApJs1R5ThRYZlEWeDC52SI6xYS4lzbdzIlOqOpZNdw/fsxdta9ZZfgHTdm/HfVt8mat
uNUr5obJB/jfGsydGIEE
GRANT
build/lease 3<build/lease.anchor <build/lease.grant >build/lease.state
test "$(wc -c <build/lease.state)" -eq 171
```

The 171-byte reply is the new checkpoint. To authorize a write, supply
that checkpoint, tick 101, the authenticated owner and the resource.
The grant is unchanged. The last four bytes printed below encode the
highest token used to write, `01 00 00 00`. Reusing it must fail with
status 1 and no output.

```sh
writer() {
  head -c 96 build/lease.anchor
  cat "$1"
  printf '\145\000\000\000\007\001'
}
writer build/lease.state >build/lease.writer
build/lease 3<build/lease.writer <build/lease.grant >build/lease.used
od -An -v -tx1 -N16 build/lease.used
writer build/lease.used >build/lease.retry
if build/lease 3<build/lease.retry <build/lease.grant >build/lease.denied; then
  exit 1
else
  test "$?" -eq 1
  test ! -s build/lease.denied
fi
```

## Trust boundary

The [Linux adapter](linux.blade) handles one request. Only the 186-byte
record on standard input is untrusted. A supervisor supplies a 273-byte
anchor on descriptor 3. Both streams must end at EOF. The anchor holds
three distinct pinned Ed25519 public keys in voter order (96 bytes),
the current checkpoint, a four-byte logical tick, a one-byte caller ID
and a one-byte resource ID. Use a separate key set for each deployment.

- Caller 0 submits a signed transition at the supplied tick. The trusted
  voters must authorize the operation, including who can revoke a lease.
- Callers 1–255 request a write for the specified resource. Authenticate
  the caller outside this service. Never let the client set the anchor.
- Serialize access to **one** durable checkpoint. Supply a nondecreasing
  tick. Accept a reply only after reading all 171 bytes and observing
  exit 0. Exit 1 means rejection or I/O failure. Discard any partial
  output. Commit the checkpoint and the authorized write atomically.

Restoring an old checkpoint or letting replicas commit independently
breaks fencing. This example does not implement consensus, durable
storage, client authentication or a wall clock.

## Transitions and fencing

[Lease.propose](logic.blade) takes the checkpoint, tick and a 10-byte
intent. Encode the action, resource (0–2), owner and TTL as one byte
each, followed by the four-byte predecessor token and two voter IDs.
All multibyte integers are unsigned little-endian. Every accepted
transition increments the global token by one, including transitions
that clear a lease. Counters and deadlines cannot wrap.

| Action | Required state and effect |
| --- | --- |
| 1 Acquire | Empty slot and predecessor 0. Grant for 1–32 ticks. |
| 2 Renew | Live lease. Grant a new token for 1–32 ticks and extend the deadline. |
| 3 Release | Live lease. Clear the slot. |
| 4 Revoke | Live lease. Clear the slot by administrative decision. |
| 5 Expire | At or past the exclusive deadline. Clear the slot before reuse. |
| 6 Advance | Increment the epoch and clear all slots. Preserve the write watermark. |

Actions 2–5 must match the slot owner and predecessor token. Only grants
use a nonzero TTL. Advance requires zero resource, owner and predecessor.
Proposals and votes return the new token or zero on failure. Use fixed
58-byte and 64-byte output buffers respectively. Rejection clears them.

The proposal is the first 58 bytes of a record. Voters sign these bytes
with `Lease.vote`. Each voter must validate the intent against the same
committed state and **persist its highest vote before releasing the
signature**. Each signing key belongs to one voter. Two quorums always
share at least one voter, so honest voters that never sign twice for a
token prevent conflicting certificates. Lost votes may stall progress.

| Offset | Bytes | Record field |
| ---: | ---: | --- |
| 0 | 4 | ASCII `LSE1` |
| 4 | 4 | Action, resource, owner, TTL |
| 8 | 16 | Resulting epoch, tick, token, predecessor (four bytes each) |
| 24 | 32 | SHA-256 of the previous complete signed record |
| 56 | 2 | Voter IDs in increasing order from 0–2 |
| 58 | 128 | Two 64-byte Ed25519 signatures in voter order |

Initialize the checkpoint to epoch 1 with every other byte zero. Its
first 16 bytes hold epoch, tick, global token and write watermark (four
bytes each). The next 32 hold SHA-256 of the most recent signed record.
Each of the three 41-byte slots stores owner, four-byte deadline,
four-byte grant token and SHA-256 of the exact grant. Empty slots are
all zero.

`Lease.transact` returns 1 for a committed transition, 2 for an authorized
write, or 0 with a cleared output on rejection. A write presents the
original signed grant for a live lease in the current epoch. It advances
only the tick and the write watermark. This models one ordered storage
stream. Once token 3 writes, even a live holder of token 2 on another
resource must renew before writing.

## Replay and check the protocol

```sh
lease=examples/lease_lock
build/blade_rel build --nonfunc --invariants --std "$lease/replay.blade" \
  "$lease/logic.blade" "$lease/service.blade" -o build/lease-replay
build/blade_rel verify build/lease-replay
build/lease-replay
```

Replay exits silently with status 0. The [auditor](replay.blade) signs
12 transitions and replays them twice, checking a fixed SHA-256 digest
of all 12 checkpoints generated independently with Node's crypto module.
After each transition it checks all 256 owner IDs for every resource
at the current tick and the next 32 ticks. It also tests overlapping
quorums, conflicting signed histories, expiry, revocation, stale writes
and forged signatures. [LeaseService](service.blade) runs through
640 schedules pairing 40 cases with 16 transfer sizes. Five boundary
cases at the same transfer sizes bring the total to 720. They cover
one-key setups, records missing a quorum signature, writes that stop
after 170 of 171 bytes, zero epochs and zero tokens. These are bounded
tests, not a proof about arbitrary distributed executions.
