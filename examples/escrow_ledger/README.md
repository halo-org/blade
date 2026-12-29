# Settle a signed escrow without changing the supply

This example moves whole units among three accounts and two escrow
slots. Every debit has an equal credit. A hold moves units from the
payer's available balance to its held balance. The escrow slot tracks
those same units, so it does **not** count toward the supply a second
time. The service checks the sum of all available and held balances
against the initial supply before returning a new checkpoint.

## Transfer 20 units and hold 80

Run `./bootstrap.sh build` at the repository root. Accounts 0, 1 and 2
start with 150, 60 and 30 units. **All fixed keys and seeds here are
test fixtures only.** The three 32-byte seeds contain consecutive bytes
starting at hex `20`, `60` and `a0` respectively. Never deploy these keys.

```sh
ledger=examples/escrow_ledger
build/blade_rel build --nonfunc --invariants --std "$ledger/linux.blade" \
  "$ledger/logic.blade" "$ledger/service.blade" -o build/escrow
build/blade_rel verify build/escrow
base64 -d >build/book.anchor <<'ANCHOR'
Kay64UG8yvCyLhqU000LxzYeUm0L/hLIl5S8kyKWbdcXRVO0Vt3fxpCOyrHBAf5qsh4rqgYXeVt9
Q6Y0gpk/1U/QmczUfXiT3+nsJEFOyw2bVCAjKq0w2RxGW+M8vmXEbGVkZ2VyLWRlbW8tMDAwMQAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAACWAAAAAAAAAAAAAAA8AAAAAAAA
AAAAAAAeAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA8AAAAAAAAAAKAAAA
ANCHOR
base64 -d >build/book.transfer <<'TRANSFER'
RVNMMQEAAf8UAAAAAQAAAAAAAAAAAAAACgAAAAEAAABsZWRnZXItZGVtby0wMDAxAAAAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAADEwF3Zi5MqiNgx4DIFJQ0fTdqPeP1EtHkNVlvsyVPq7PDl
UZ+quKHS5bR8w/tZlgvgUTnGun3Re4V0JyATqD0O
TRANSFER
build/escrow 3<build/book.anchor <build/book.transfer >build/book.paid
test "$(wc -c <build/book.paid)" -eq 104
```

At tick 10, account 0 paid account 1. Use the 104-byte reply as the new
checkpoint and advance to tick 11. Account 0 now places 80 units on hold
for account 2 until tick 18. The three words printed below are account
0's available balance (50), held balance (80) and nonce (2). Repeating
the hold against the resulting checkpoint must fail without output.

```sh
base64 -d >build/book.hold <<'HOLD'
RVNMMQIAAgBQAAAAAgAAAAAAAAASAAAACwAAAAIAAABsZWRnZXItZGVtby0wMDAxfp21AU63CnQR
2GbDK7m7oT42UjayzypXss3IimSJZ5gVpbxmFRXMdwefownMjg2bVd8hXaz9xiSgK1Nvax9Z/5a4
lE8YVhGlR6cQq2HdkrslzuIb9FIdzoSHUtvTJAUD
HOLD
anchor() {
  head -c 112 build/book.anchor
  cat "$1"
  printf '\360\000\000\000\000\000\000\000\013\000\000\000'
}
anchor build/book.paid >build/book.next
build/escrow 3<build/book.next <build/book.hold >build/book.held
od -An -v -tx1 -j40 -N12 build/book.held
anchor build/book.held >build/book.retry
if build/escrow 3<build/book.retry <build/book.hold >build/book.denied; then
  exit 1
else
  test "$?" -eq 1
  test ! -s build/book.denied
fi
```

## Signing and settlement

[Ledger.prepare](logic.blade) takes a trusted anchor and a 20-byte intent.
It fills an 80-byte message and returns the next ledger sequence. The
signer checks the message and appends a 64-byte Ed25519 signature over
all 80 bytes. The [service](service.blade) needs only public keys.

| Action | Signer | Debit | Credit |
| --- | --- | --- | --- |
| 1 Transfer | Payer | Payer available | Payee available |
| 2 Hold | Payer | Payer available | Payer held |
| 3 Capture | Payee | Payer held | Payee available |
| 4 Refund | Payee | Payer held | Payer available |
| 5 Expire | Payer | Payer held | Payer available |

Amounts must be positive. The payer and payee must differ. Capture and
refund can settle part or all of a hold **before** its deadline. At or
after the deadline, only an explicit expiry for the entire remainder
can close it. A zero remainder frees the slot. The original hold ID
prevents a late command from targeting a new hold in the same slot.

Each accepted command advances the global sequence and only the signer's
nonce, both by exactly one. Neither wraps. Each account's available plus
held balance must fit in 32 bits. This leaves room to refund every hold
even after incoming transfers. The service computes sums in 64 bits.
It checks both posting deltas, reconciles held balances to pending slots
and checks the total supply before publishing either side of the entry.

## Binary format

All multibyte integers are unsigned little-endian. The [Linux adapter](linux.blade)
reads a 228-byte trusted anchor on descriptor 3 and a 144-byte signed
command on standard input. Both streams must end at EOF.

The anchor contains three distinct 32-byte public keys in account order,
a unique nonzero 16-byte ledger ID, the checkpoint, an eight-byte initial
supply and a four-byte logical tick. The tick cannot go backwards.

| Offset | Bytes | Signed command |
| ---: | ---: | --- |
| 0 | 4 | ASCII `ESL1` |
| 4 | 4 | Action, payer, payee, slot (one byte each) |
| 8 | 16 | Amount, signer nonce, hold ID, deadline (four bytes each) |
| 24 | 8 | Tick and next sequence (four bytes each) |
| 32 | 16 | Ledger ID |
| 48 | 32 | Previous receipt hash |
| 80 | 64 | Signature |

The intent occupies bytes 4–23. Use account IDs 0–2. A transfer uses
slot 255 and zero hold ID and deadline. A hold needs an empty slot (0 or
1), hold ID zero and a deadline 1–32 ticks ahead. Its sequence becomes
the hold ID. Other actions repeat its slot, parties, ID and deadline.

The checkpoint starts with four-byte sequence and tick fields followed
by a 32-byte receipt hash. The remaining 64 bytes contain these tables:

- Three 12-byte accounts, each with four-byte available, held and nonce
  fields. The sum of the nonces must equal the sequence.
- Two 14-byte slots. Each holds a four-byte ID, one-byte payer and payee,
  four-byte remainder and four-byte deadline. An empty slot is all zero.

Start with only the available balances populated. Each new receipt hash
is SHA-256 of the complete signed command followed by the new 64-byte
tables. The signed command already binds the tick and sequence.

`Ledger.transact` returns 1 with the new checkpoint on success. Both
`prepare` and `transact` return 0 and clear their output on rejection.
The adapter exits 0 on success or 1 on rejection or I/O failure. Discard
partial replies. A supervisor must pin the keys, ledger ID, supply and
genesis state, serialize requests and atomically persist the complete
checkpoint only after exit 0. The chain cannot prevent replay if the
supervisor restores an old checkpoint.

## Check the journal

```sh
ledger=examples/escrow_ledger
build/blade_rel build --nonfunc --invariants --std "$ledger/replay.blade" \
  "$ledger/logic.blade" "$ledger/service.blade" -o build/escrow-replay
build/blade_rel verify build/escrow-replay
build/escrow-replay
```

Replay exits silently with status 0. The [auditor](replay.blade) replays
12 signed commands twice, checking every account, slot, nonce and supply
after each step. A digest of the 12 checkpoints matches an independent
fixture generated with Node's crypto module. Negative cases include
correctly signed overspending, stale nonces, expired captures, incorrect
receipt hashes, forged signatures and a one-bit change at each byte of
the first command. In-memory handlers exercise 640 schedules pairing
40 cases with 16 transfer sizes. Five boundary cases at the same transfer
sizes bring the total to 720. They cover one-key setups, commands without
a signature, writes that stop after 103 of 104 bytes, zero nonces and
zero serial numbers.
