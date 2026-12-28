# Verify a signed audit log

Send one to four records to the verifier and close standard input. It
prints the records only after the whole batch passes verification. Run
these commands from the repository root after building the compiler.

```sh
log=examples/audit_log
build/blade_rel build --nonfunc --invariants --std "$log/linux.blade" \
  "$log/audit.blade" "$log/service.blade" -o build/audit-log
build/blade_rel verify build/audit-log
sample() {
  printf '\131\001\344'
  head -c 484 "$log/sample.token"
}
sample | build/audit-log
```

The output is `0 7 42 3 6f6b`. The fields are the sequence number,
event time, actor, action and detail bytes. The detail is lowercase hex
so arbitrary bytes cannot add lines to the report.

Try a duplicate sequence number. The verifier prints nothing and exits
with status 1, even though the first record passed.

```sh
{ sample; sample; } | build/audit-log
```

## What a record means

Each frame is a CBOR byte string. The three bytes `59 01 e4` in hex
introduce a 484-byte [capability token](../../src/std/encoding/token.blade).
The newline in the sample file is not part of the frame. The verifier
checks the Ed25519 signature, target `[7, 12, 1]` and validity interval
`issued <= now < expires` before decoding the signed payload.

The payload is one CBOR array `[sequence, time, actor, action, detail]`.
The first four fields are unsigned integers. Sequence numbers start at
zero and increase by one. Times cannot decrease or exceed the clock
reading for the frame. The actor fits in 32 bits and the action in 16.
The detail is a byte string of at most 32 bytes.

[Audit](audit.blade) stages verified records in a 256-byte trace ring
without overwriting earlier records. [The service](service.blade) reads
a full frame across short reads and checks the monotonic clock once per
record. Empty input, a partial frame, a fifth record, a failed or
regressing clock, or an invalid record rejects the batch. The service
retries short writes. If output fails, a prefix may already have been
written. Check the exit status before using the report.

This is a local demonstration. The replay publishes the signing seed.
Do not use the sample key for trust. Times are monotonic nanoseconds,
not wall-clock timestamps. Sequence numbers reset on each invocation.
The verifier cannot detect replay across runs or a missing suffix of
whole records.

## Replay with no operating system calls

```sh
log=examples/audit_log
build/blade_rel build --nonfunc --invariants --std "$log/replay.blade" \
  "$log/audit.blade" "$log/service.blade" -o build/audit-replay
build/blade_rel verify build/audit-replay
build/audit-replay
```

[The replay](replay.blade) runs the same service with an in-memory
console and clock. It checks every truncated first frame and every
incorrect opening byte, then tests fragmented batches, bad signatures,
expired tokens, clock faults and limited output space. Success is silent
and returns status 0.
