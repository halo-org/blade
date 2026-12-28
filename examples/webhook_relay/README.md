# Relay a batch of signed webhooks

The relay reads up to 128 records from standard input. It verifies each
signature, checks the message format and rejects duplicate event IDs.
It writes nothing until it has accepted the entire batch. It preserves
input order, even when the IDs are out of order.

## Run the Linux adapter

From the repository root, run `./bootstrap.sh build` once. Then build and
verify the executable and feed it [two signed events](sample.hex).

```sh
hooks=examples/webhook_relay
build/blade_rel build --nonfunc --invariants --std "$hooks/linux.blade" \
  "$hooks/logic.blade" "$hooks/service.blade" -o build/webhook-relay
build/blade_rel verify build/webhook-relay
build/webhook-relay <"$hooks/sample.hex"
```

This prints `ffffffff:2:deploy01` and `00010000:1:status42` on separate
lines. Each output record is 20 bytes: eight lowercase hexadecimal digits
for the ID, a colon, one topic digit, a colon, eight message bytes and LF.
Only the separators at offsets 8 and 10 have special meaning.

In the same shell, append a second copy of the sample. Even the two valid
records at the start must not reach the output. The check prints nothing
on success.

```sh
if cat "$hooks/sample.hex" "$hooks/sample.hex" | build/webhook-relay >build/rejected; then
  exit 1
else
  test "$?" -eq 1
  test ! -s build/rejected
fi
```

## Wire format and trust

Each input line is 176 lowercase hexadecimal digits followed by LF.
The decoded bytes are a 24-byte canonical CBOR array followed by its
64-byte Ed25519 signature. The signature covers the exact CBOR bytes,
not the hex encoding or LF. The array has four elements:

1. The text `hook/v1` identifies the protocol.
2. The unsigned event ID is between 65536 and 4294967295 inclusive.
   Its CBOR representation always uses four argument bytes.
3. The unsigned topic is 1 or 2.
4. The message is text containing exactly eight ASCII bytes from 33 to
   126 inclusive. Spaces, control characters and non-ASCII text are invalid.

[Webhook](logic.blade) checks the signature with a fixed public key before
decoding the array. [Replay](replay.blade) contains the corresponding
public demonstration seed. Anyone can sign these examples. Do not use the
demonstration key for real messages.

[The service](service.blade) uses only the Console and Clock effects.
It reads through EOF, allowing short reads and at most five seconds
between two monotonic clock readings. It rejects an empty batch, partial
lines, excess data, failed clock readings and clock rollback. This check
cannot interrupt a blocked read. It does not establish when a message was
signed.

A fresh B-tree holds the IDs for one batch. A repeated ID rejects the
batch even if the topic or message differs. The service discards the tree
and staging buffer on failure. Callers of `Webhook.stage` must do the same
when it returns zero, since either buffer may contain partial work.
No IDs survive process exit.
The relay does not provide replay protection across runs, persistent
storage, network delivery or an exactly-once guarantee.

[The Linux adapter](linux.blade) exits with status 0 on success and 1 on
rejection or I/O failure. A write failure can leave a prefix on standard
output. Check the exit status before using the output.

## Replay without host I/O

```sh
hooks=examples/webhook_relay
build/blade_rel build --nonfunc --invariants --std "$hooks/replay.blade" \
  "$hooks/logic.blade" "$hooks/service.blade" -o build/webhook-replay
build/blade_rel verify build/webhook-replay
build/webhook-replay
```

Replay exits silently with status 0. The matrix covers 512 schedules:
16 transfer sizes, four read/write fault masks and eight pairs of clock
readings. It checks the bytes consumed and produced, clock calls and
untouched output space. Other cases cover truncated input, partial writes,
changed signatures, valid signatures over malformed CBOR, conflicting
IDs and a full 128-record batch in shuffled order.

All 21 functions declare zero heap. The Linux and replay entries require
34,776 and 63,960 stack bytes respectively. The examples suite lowers
each stack and step bound by one to check refusal. The guarded proofs
cover record sizes, field constraints, transfer bounds and clock policy.
The replay tests the combined signature and duplicate decisions.
