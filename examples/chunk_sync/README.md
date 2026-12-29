# Resume a signed snapshot transfer

ChunkSync assembles up to four 64-byte chunks from a trusted base, raw data
and canonical LZ77 blocks. It verifies the Ed25519 manifest signature, each
chunk's SHA-256 digest and the SHA-256 digest of the complete snapshot.
A checkpoint carries the verified prefix so a different process can resume
without a server-side session or heap allocation.

## Try a transfer

Run these examples from the repository root after [bootstrap](../../README.md).
The test policy on file descriptor 3 authorizes one manifest. Never accept
that policy from the party providing the request on standard input.

```sh
q=examples/chunk_sync
build/blade_rel build --invariants --nonfunc --std "$q/linux.blade" \
  "$q/logic.blade" "$q/service.blade" -o build/chunks
build/blade_rel verify build/chunks
base64 -d >build/anchor <<'ANCHOR'
Q1NBMSj/M4bksJZIrzw2Tb7TcKWKzT1KUJDt51a6lXCZnShIAAAAKs/efZ6DPi/EnkllrupyJHOj
IaFHlYFhq3LxafBwQBjjHAt8nVg9XdGYZI9Xwun06WJaG6a9SheoH4lDeVzlM8gAcHJlZml4L0JB
U0UtQ09OVEVOVC9zdWZmaXg=
ANCHOR
base64 -d >build/snapshot <<'REQUEST'
Q1NNMQAAACtLdkgWScgXtATz2H2oMgW3NSTAzeX7jLzom0M7DGApJM/efZ6DPi/EnkllrupyJHOj
IaFHlYFhq3LxafBwQBjjBAAGBkfNeKtfmEhSPaW7gOhDLZaJo6EFWNPmP+WGerFaXyAuARQHQkkt
oGI0rQrHb11d69ttGuAnz/vnRqHBO4m7i8ATkTcCDAfnXXja6oI6Dqm/Vk7rwgrgMhieKP0LACNG
830GGXDX3QACAiM9Jul/ZGmgp+A2m/uf8lBMxeADffMQx2ANGNYt7rzkyqGxAbp0kvmswPPTfq/w
0uiUAS+12zQdQ0Dg/S+vMW+U5OI2ktanx+VBpBvcbSUTUn2CeylOYm/yxHjlwDFFBg9DU0YxAAAA
KwAGaGVsbG86Q1NGMQAAACsBBxQAAGGPAQBDU0YxAAAAKwIAQ1NGMQAAACsDAiEh
REQUEST
build/chunks 3<build/anchor <build/snapshot >build/direct
test "$(wc -c <build/direct)" -eq 81
```

The 81-byte receipt contains a 41-byte header and 40 bytes of snapshot data.
The request includes a literal prefix, a repeated character compressed with
LZ77, a slice of the trusted base and a literal suffix.

## Disconnect after the first chunk

Change the requested bitmap to 1 and send only the first frame. Keep the
checkpoint and advance the trusted bitmap before opening a new connection.
Pass the checkpoint ahead of the remaining frames. The resulting receipt
must equal the one-shot receipt. Resending the first request must fail.

```sh
{
  head -c 277 build/snapshot
  printf '\001'
  dd if=build/snapshot bs=1 skip=278 count=16 2>/dev/null
} >build/start
build/chunks 3<build/anchor <build/start >build/checkpoint
test "$(wc -c <build/checkpoint)" -eq 47
od -An -v -tx1 -N9 build/checkpoint
cp build/anchor build/resuming
printf '\001' | dd of=build/resuming bs=1 seek=104 conv=notrunc 2>/dev/null
{
  head -c 278 build/snapshot
  cat build/checkpoint
  tail -c +295 build/snapshot
} >build/rest
build/chunks 3<build/resuming <build/rest >build/assembled
cmp build/direct build/assembled
od -An -v -tx1 -N9 build/assembled
if build/chunks 3<build/resuming <build/start >build/refused; then
  exit 1
else
  test "$?" -eq 1
  test ! -s build/refused
fi
```

The two lines start with 43 53 50 31 (checkpoint) and 43 53 4f 31 (receipt).
Both identify generation 43. Their last printed bytes are 01 and 0f.

## Wire contract

All offsets are zero-based. Integers are unsigned and big-endian except
inside an LZ77 payload. Each descriptor contains exactly one record ending
at EOF. No text delimiters or trailing fields are allowed.

| Trusted policy offset | Bytes | Meaning |
| --- | ---: | --- |
| 0 | 4 | CSA1 |
| 4 | 32 | Ed25519 public key |
| 36 | 4 | Last committed generation |
| 40 | 32 | Expected target digest |
| 72 | 32 | SHA-256 of all 277 signed manifest bytes, including the signature |
| 104 | 1 | Previously accepted prefix bitmap, initially zero |
| 105 | 0–256 | Base snapshot whose digest the manifest names |

| Request offset | Bytes | Meaning |
| --- | ---: | --- |
| 0 | 4 | CSM1 |
| 4 | 4 | Next generation, exactly one above the policy value, no wrap |
| 8 | 32 | SHA-256 of the base snapshot |
| 40 | 32 | SHA-256 of concatenated raw chunks |
| 72 | 1 | Number of active chunks, 1–4 |
| 73 | 140 | Four ordered 35-byte entries. Unused entries must be zero. |
| 213 | 64 | Ed25519 signature over the first 213 bytes |
| 277 | 1 | Requested prefix bitmap |
| 278 | variable | Prior checkpoint if resuming, then exactly the new frames |

Each active entry starts with three bytes: mode, raw size (1–64) and
argument. The remaining 32 bytes are the raw chunk digest. Mode 0 uses
the raw size as the argument. Mode 1 uses the encoded size, strictly less
than the raw size. Mode 2 uses an offset in the trusted base.

Only low-bit prefixes 0, 1, 3, 7 and 15 are valid. A request must strictly
extend the previous prefix without crossing the active count. New frames
appear in ascending order starting at the first missing chunk. Each starts
with CSF1, the four-byte generation, a one-byte index and a one-byte payload
length. This length equals the signed argument except for base copies,
which require zero bytes. The request limit is 615 bytes.

The [block codec](../../src/std/crypto/compress.blade) starts with a little-
endian raw size. Tags below 128 introduce 1–128 literals. Other tags encode
a match of 4–131 bytes followed by a little-endian two-byte distance.
Decoding is bounded by the signed raw size. Re-encoding must reproduce the
exact payload, so alternate encodings of identical bytes are rejected.

A checkpoint (CSP1) or receipt (CSO1) starts with the four-byte tag, the
four-byte generation, one bitmap byte and the 32-byte target digest. Raw
prefix bytes follow. On resume every saved chunk is checked again against
the signed table. A checkpoint does not assert that the remaining chunks
exist. Only a receipt covers the entire snapshot. Neither response is a
new signature.

## Publication and failure

The pure assemble function takes disjoint policy, request and 297-byte
output slices. A return value of 42–297 is the number of bytes published.
Errors leave the output unchanged: 1 format, 2 binding, 3 signature,
4 generation, 5 table, 6 progress, 7 checkpoint, 8 frame order or generation,
9 expansion, 10 chunk digest, 11 trailing data and 12 final digest.

The Linux command returns 0 on success or 1 on failure. Validation and input
failures produce no output. A failed write can leave a partial record in the
transport. Stage output privately and discard it on any nonzero exit. The
caller must persist a checkpoint and its bitmap atomically, serialize policy
updates, and install the completed snapshot and advance the generation only
after receiving a full receipt. Reusing stale policy state permits replay.

## Run the deterministic checks

```sh
q=examples/chunk_sync
build/blade_rel build --invariants --nonfunc --std "$q/replay.blade" \
  "$q/logic.blade" "$q/service.blade" -o build/chunk-replay
build/blade_rel verify build/chunk-replay
build/chunk-replay
```

Replay exits silently with status 0. The memory host runs 512 schedules,
including short I/O, faults, interrupted writes and reconnection with a
saved prefix. For the direct and resumed requests it rejects all 697 proper
truncations and all 5,576 single-bit changes. It hashes the error codes in
byte order, truncation first and then bit 0 through bit 7. The expected
hashes and binary fixtures come from a separate Node oracle using its
Ed25519 and SHA-256 implementations and an independent LZ77 codec. Replay
uses only Blade. Signed negative fixtures also exercise invalid tables and
whole-snapshot mismatch after the policy pin and signature checks pass.

Resource checks cover stack, steps and zero heap. Local proof clauses
cover input bounds, result ranges and loop counters. Transcript tests,
not those clauses, check cryptographic and end-to-end behavior.
