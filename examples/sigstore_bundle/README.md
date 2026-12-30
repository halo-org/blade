# Verify a logged artifact after its certificate expires

The certificate expired at second 1,200. It is now second 5,000. Should
this signature still count? The log signed an entry at second 1,100,
inside the certificate's validity window. The entry belongs to a tree of
13 leaves that extends the five-leaf checkpoint you already trust. The
verifier accepts it and signs a 256-byte receipt.

This is a Sigstore-inspired example with a small binary protocol. It does
not parse Sigstore bundles, X.509, JSON or public log formats. No network,
system clock or persistent storage is available to the verifier. **Supply
your own trusted policy on descriptor 3.** Never let the bundle presenter
choose the keys, identity, digest, checkpoint, clock or receipt seed.

## Verify the bundle

Run these three blocks in order from the repository root on Linux after
``./bootstrap.sh build``. Use a POSIX shell and GNU coreutils. Every key and
seed in these fixtures is public test data. Do not reuse them.

The artifact is the byte string ``Bundle offline example artifact`` without
a newline. The caller supplies its SHA-256 digest in the policy. In a real
integration, hash the exact bytes that you intend to use and keep them
unchanged until use. The service verifies a signature over the digest,
not a file path or the bytes on disk.

```sh
d=examples/sigstore_bundle
build/blade_rel build --nonfunc --invariants --std "$d/linux.blade" \
  "$d/logic.blade" "$d/service.blade" -o build/bundle-check
build/blade_rel verify build/bundle-check
base64 -d >build/bundle.pin <<'PIN'
UElOMQAAE4gAAAJYAAAABQAAAyAAAAAAAAAAAAAAAADBL3CIjijCA0qiV1GlkFObpzYh3sdRM4YM
EYb2oyQEhotjJCTDxKbfi9BwzkaVhCFqx02b1OkfuKrT3Z5sJ1cRpeqT7vKr9ev58l3SMDLHrzwN
xLijxXq4+/X75FtgBhuT6jelRWi4U7H8J/3FCtQSOiGzFREsMLHpUVHB/mfz57HKBU3x9PP5zunr
OnjX/gtpzkankxIq9NdrmSvA4jSmZxy6zeNknDEdhO6mec88HeN6J9vGAyUp1V5Dycqte3S0FQOI
AdVdnWniK/O5Q3U/PIOfZHnJp8JAAt0SdTJoKuZxWoAARGhZKQWt7bLwiVGOwIe0y5Ixbssnsfmz
kHTb
PIN
base64 -d >build/bundle.wire <<'WIRE'
Qk5EMQAEBQBTVEgxAAAADQAABXgAAAAA7o+onj5jneysAZeFd9ZWMvGprr+IYC+RGUxOc6G6H+WV
84G9ghdTgJly6qQ+w5G3HHxYF33T7j/B+rkpbsPiHWManpjylBlal5rYvEVcGPBSV0KNl2XhHton
bRzZ5KMKAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
AAAAAOUA1XrZZzSgIp2dP0k0GacZw9NoUEckJj9afu2sB+BAPWjkoNjO3M+fSzddYBjU9gJVa7Ee
oyTeE8BEb7W654sn97RTPePPcvxoKdi1YrMVHGsBpFTurCSjbojq4pOkyZ4L68TmLPZiEuBY4gxs
0tCtdpTzuorz443lcpLaPkp2bfkc66EvJg9O78qyWowEAqngO0s1QoGPLQGrR+VmPSgAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
Q1JUMQAAA4QAAASwAAAAAD+D4qYTBYRKmNZLQRQMwIzPE488ZGu1pS1ZPolZhnJGpeqT7vKr9ev5
8l3SMDLHrzwNxLijxXq4+/X75FtgBhuT6jelRWi4U7H8J/3FCtQSOiGzFREsMLHpUVHB/mfz5zaK
Kni9za5Fc8Tg6klFzi6qo8erJAcU1XSKLxZkj8U0QtqndM7DKdjoTIaabIvWC/9nnSBS30A3nF0v
eYGh1QVBUlQxscoFTfH08/nO6es6eNf+C2nORqeTEir012uZK8DiNKY4UvWWnL/066vgSd9+mVJN
uLWIS8B10mM2sB56aIPYy0Cw/X7vUFmK25B/I0iIuZx3gywZDux3ula2Kl5rUGkBRU5UMQAAAAoA
AARM4ZIZSkgWQLPk1ztoCVclgK6HlEeLNv+Xon+JLOmrufD5IABWH5rOMnU889GVVMffY8rIk7fC
APMU6hYCuWXRlqfU8bKAJzBbQ4YHe9bcRDUubvEZAhRfrqBNyePq2XHd4tKdSu5eb1X6GcS49rwp
LSLGLCoVAAOG6luF9bcHtAuO4Nl5E3G9d9jHTg2u8lWjS1AucxJfifNl6Aqny6L3agyanOfwe+T4
p0oYHfUIfEQDBu58asFLiIpfKuwTfK+zKjERXJd32eeEeJOdlhNJ19naRDjQQ9tJhjYGhE4E/Yli
XJ6AcMjMw+l5eeXBvVmF7uQiZhaUACWP7g09yBlEPmfWqwQ+RXhjCL3MJL0HSvhQJec2w5Cizzhb
SPTVZnTu
WIRE
build/bundle-check 3<build/bundle.pin <build/bundle.wire >build/bundle.ok
echo '0be26690fe06266812847045b5a2d2b3496ef749b37c1fff5efa71ee8095fcc6  build/bundle.ok' | sha256sum -c --status
od -An -tx1 -N8 build/bundle.ok
```

The command checks the entire result against the fixture digest. It
prints ``41 43 42 31 00 04 05 00``: ``ACB1``, a zero reason, four inclusion
nodes, five consistency nodes and a reserved zero.

## Deny a late entry and report a split view

The second bundle has a valid log signature and a new signed tree head.
Its integrated time of 1,201 misses the certificate window by one second.
Expect exit 1 and ``42 41 44 31 00 00 00 09``, an unsigned ``BAD1`` denial.

The third input asks an audit question instead: did one log sign two
different roots at size 13? Expect exit 2 and ``43 4f 4e 31 01 00 00 00``,
a signed ``CON1`` conflict witness. This is not permission to use an artifact.

```sh
base64 -d >build/bundle.late <<'LATE'
Qk5EMQAEBQBTVEgxAAAADQAABXgAAAAAz4wWu2EJ+jI0Aqr40ZdHCLlKXJrpNVIKCalj7Sdg+AVg
LK/AbClNS9YpqbH5JxG7u4IoGpmts4UFRVXGNR/O5/1H3saaHd2pXfuUI9m4iUJabwPXFKt6030B
ELKEXqoBAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
AAAAAOUA1XrZZzSgIp2dP0k0GacZw9NoUEckJj9afu2sB+BAPWjkoNjO3M+fSzddYBjU9gJVa7Ee
oyTeE8BEb7W654sn97RTPePPcvxoKdi1YrMVHGsBpFTurCSjbojq4pOkyZ4L68TmLPZiEuBY4gxs
0tCtdpTzuorz443lcpLaPkp2XyWNGMCjcT8mr0DVkQrAyVho0QIO9iFR/xGl56BgT6MAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
Q1JUMQAAA4QAAASwAAAAAD+D4qYTBYRKmNZLQRQMwIzPE488ZGu1pS1ZPolZhnJGpeqT7vKr9ev5
8l3SMDLHrzwNxLijxXq4+/X75FtgBhuT6jelRWi4U7H8J/3FCtQSOiGzFREsMLHpUVHB/mfz5zaK
Kni9za5Fc8Tg6klFzi6qo8erJAcU1XSKLxZkj8U0QtqndM7DKdjoTIaabIvWC/9nnSBS30A3nF0v
eYGh1QVBUlQxscoFTfH08/nO6es6eNf+C2nORqeTEir012uZK8DiNKY4UvWWnL/066vgSd9+mVJN
uLWIS8B10mM2sB56aIPYy0Cw/X7vUFmK25B/I0iIuZx3gywZDux3ula2Kl5rUGkBRU5UMQAAAAoA
AASx4ZIZSkgWQLPk1ztoCVclgK6HlEeLNv+Xon+JLOmrufD5IABWH5rOMnU889GVVMffY8rIk7fC
APMU6hYCuWXRlpLcryjOIvvp+o1wFPSjyBbpW+cBcYYtrgdLD7qH7PMu9YIdEx2sDv/OlHnIzzCS
A4ufRhokC6Zb+TyjsmQWSgiO4Nl5E3G9d9jHTg2u8lWjS1AucxJfifNl6Aqny6L3agyanOfwe+T4
p0oYHfUIfEQDBu58asFLiIpfKuwTfK+zKjERXJd32eeEeJOdlhNJ19naRDjQQ9tJhjYGhE4E/Yli
XJ6AcMjMw+l5eeXBvVmF7uQiZhaUACWP7g09yBlEPqlv3WmAm7x44F/idUc9MriB/u+yOVY6OPuE
FT0JKkXd
LATE
if build/bundle-check 3<build/bundle.pin <build/bundle.late >build/bundle.no; then
  exit 1
else
  test "$?" -eq 1
fi
echo '5e6017f029b4c3fd42f0f409a234a4f805c61294a401b925922d66cca066207b  build/bundle.no' | sha256sum -c --status
od -An -tx1 -N8 build/bundle.no
base64 -d >build/bundle.pair <<'PAIR'
Qk5EMQEAAABTVEgxAAAADQAABRQAAAAA/OUsp30802Cvg6jxjATd7Eaxs3tmMgTSzuaGOiCTIFFe
VCyYugANfdGHn05moJKvbNosV2GeSXPPH+a9kJ6ImpCE7BtUyhh50OzzZd8EqS6cw9/khioHhggF
/4InVRcKU1RIMQAAAA0AAAV4AAAAAF0qHh4tsI40f0Tg3IBXApvTm/0Jjum35VFf3RQgyHXDLRjZ
7LIsTIqGZo/A86tjTZWxAj0Ptp+xlU0CVVmh2tJCUTFKylG6qj4qUIAInxsdyk8hkzv77IwKFhtG
wW0pBAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAIdRLmeUxfmR41Qjx+vvqMIMJbpIqck5WllV
sNUdyDqm
PAIR
if build/bundle-check 3<build/bundle.pin <build/bundle.pair >build/bundle.conflict; then
  exit 1
else
  test "$?" -eq 2
fi
echo 'cd4e0caf0795916e7491df98294197e402e8e9522e3177f3ddc0dcc8653a9a14  build/bundle.conflict' | sha256sum -c --status
od -An -tx1 -N8 build/bundle.conflict
```

## Replay without host I/O

```sh
d=examples/sigstore_bundle
build/blade_rel build --nonfunc --invariants --std "$d/replay.blade" \
  "$d/logic.blade" "$d/service.blade" -o build/bundle-replay
build/blade_rel verify build/bundle-replay
build/bundle-replay
```

Replay exits silently with status 0. It runs 1,511 schedules through the
same service and two independent memory hosts. They cover 153 named
cases, every shorter input length on both streams, an extra byte on each
stream and 36 schedules for chunking, read failures, write failures and
partial output. Tests include both certificate endpoints, unbalanced
trees, each path position in the example, two orders of each audit pair,
and a changed consistency path with a stale signature.

Direct calls to ``evaluate`` also flip each of the 10,560 input bits, check
short and long input records, and verify that incorrectly sized output
buffers remain unchanged. A checksum catches a single flip. Many named
cases instead have fresh checksums, signatures and Merkle roots so that
they reach the intended policy or proof check.

## Service contract

``logic.blade`` exports the pure verifier. Pass it 288 policy bytes, 1,032
bundle bytes and a writable 256-byte buffer. It returns the number of
bytes written: 256 for either signed result, 8 for a denial, or 0 for a
wrong buffer length or a signing failure. No other bytes are published.

``service.blade`` reads one policy through ``Trust`` and one bundle through
``Console``. Both streams must end immediately after the record. Close the
write ends of pipes to signal EOF. ``linux.blade`` maps the streams to
descriptor 3 and standard input and writes the result to standard output.
The process handles a single request.

| Exit | Output | Meaning |
| ---: | --- | --- |
| 0 | 256 bytes starting with ``ACB1`` | Accepted artifact digest |
| 1 | Eight bytes starting with ``BAD1`` | Rejected input or no conflict |
| 1 | Empty or incomplete record | Wrong input length, I/O or signing failure |
| 2 | 256 bytes starting with ``CON1`` | Conflict, never acceptance |

Check the exit status, length, tag, signature and commitments before
acting on a signed result. Pin the receipt public key independently. It
is not the log key. The verifier retries positive short reads and writes,
not negative results or stalled writes. A failed write can leave a
prefix. Discard it. The Linux host can also terminate on a broken pipe.

## Binary formats

Offsets start at zero. Integers are unsigned 32-bit big-endian unless
specified as bytes. Times are seconds on one caller-defined epoch.
Tags are four ASCII bytes. Each digest is SHA-256. Each signature is a
64-byte Ed25519 signature on the preceding body of its own record,
including the tag. Reserved bytes and unused slots must be zero.

### Trusted policy, 288 bytes

| Offset | Contents |
| ---: | --- |
| 0 | ``PIN1`` |
| 4 | Current time |
| 8 | Maximum certificate duration, 1 to 3,600 seconds |
| 12 | Prior tree size, 1 to 16 leaves |
| 16 | Prior checkpoint time, nonzero and no later than current time |
| 20 | 12 reserved bytes |
| 32, 64 | CA and log public keys, 32 bytes each |
| 96, 128 | Required subject and issuer IDs, 32 bytes each |
| 160, 192 | Artifact digest and prior Merkle root |
| 224 | Private 32-byte receipt seed |
| 256 | Digest of the first 256 bytes |

None of the seven 32-byte fields before the checksum may be all zero.
The CA, log, derived receipt key and certified leaf key have distinct
roles and may not coincide. Subject and issuer are opaque, exact byte
matches. No name normalization or wildcard matching takes place.
Checksums detect corruption, not forgery. Protect the whole policy,
including its checksum. Authenticate the prior checkpoint before pinning
it. The service never updates or persists it.

### Bundle, 1,032 bytes

| Offset | Contents |
| ---: | --- |
| 0 | ``BND1`` |
| 4 | Mode byte: 0 for verification, 1 for audit |
| 5, 6 | Inclusion and consistency node counts, one byte each |
| 7 | Reserved byte |
| 8, 120 | Two 112-byte signed tree head slots |
| 232 | Up to five consistency nodes, 32 bytes each |
| 392 | Log signature on an unequal-size audit response |
| 456 | 176-byte signed certificate |
| 632 | 100-byte signed artifact statement |
| 732 | 140-byte signed log entry |
| 872 | Up to four inclusion nodes, 32 bytes each |
| 1,000 | Digest of the first 1,000 bytes |

A signed head contains ``STH1``, size, time, four reserved bytes and root.
The pinned log signs those 48 bytes. Sizes range from 1 through 16. Head
times must be nonzero and no later than the policy clock.

In verification mode the second head and response signature are unused.
The first head may not predate the prior checkpoint or shrink its tree.
The following records all use offsets relative to their own start:

- The CA signs ``CRT1``, start and end times, four reserved bytes, the
  ephemeral public key at 16, subject at 48 and issuer at 80. The start
  must be positive and strictly before the end. The difference cannot
  exceed the policy limit.
- The ephemeral key signs ``ART1`` and the pinned artifact digest.
- The log signs ``ENT1``, the zero-based leaf index, integrated time and
  digests of the entire signed certificate and signed artifact statement
  at 12 and 44. The integrated time must be within the closed certificate
  interval and no later than the head time. The current clock bounds the
  head, not the lifetime of the certificate.

### Checking the paths

The Merkle tree uses the RFC 6962 split rule. Hash a zero byte followed
by the signed entry to obtain the leaf. Hash a byte of value one followed
by the left and right hashes in that order to obtain an internal node.
Split a subtree at the largest power of two strictly smaller than its
size. Do not duplicate or pad leaves.

Both paths list sibling hashes from bottom to top. The verifier derives
all directions and exact lengths from the index and sizes. For inclusion,
descend to the indexed leaf and fold the siblings back to the signed root.
For consistency, descend to the subtree that ends at the old prefix
boundary. If the old size is a power of two, start from its trusted root.
Otherwise the proof starts with the boundary subtree hash. Each left
sibling extends both reconstructed roots. Each right sibling extends only
the new one. Both roots must match. Equal sizes require an empty proof
and the same root.

### Audit evidence

In audit mode the inclusion count and bytes 456 through 999 must be zero.
Both heads must verify under the pinned log key. Audit compares them to
each other, not to the policy's prior root. Sort by increasing size and
then by root bytes in ascending order.

- **Reason 1:** Equal sizes with different roots are direct evidence of
  a split view. No consistency nodes or response signature are allowed.
  Different timestamps alone do not qualify.
- **Reason 2:** For unequal sizes the log must sign the consistency
  response. Its 392-byte body consists of ``CNS1``, the one-byte consistency
  count, three zero bytes, both complete signed heads in sorted order and
  the 160-byte consistency slot. Only an authenticated, correctly sized
  path that fails root reconstruction qualifies. A malformed path or an
  unsigned substitution is a denial, not evidence.

Reason 2 attests to an inconsistent response. It does **not** prove that
no other path could connect the roots. Keep both heads, the signed
response and the policy's public fields for independent inspection.
Reversing the input heads leaves the signed witness byte-for-byte equal.

### Signed results, 256 bytes

The receipt key signs bytes 0 through 191. Both result types contain the
tag at 0, reason byte at 4, input counts at 5 and 6, reserved byte at 7,
clock and prior size at 8 and 12, digest of the first 224 policy bytes at
32 and log public key at 64. The policy commitment excludes the seed and
private policy checksum.

| Offset | ``ACB1`` (reason 0) | ``CON1`` (reason 1 or 2) |
| ---: | --- | --- |
| 16, 20 | Index and integrated time | First sorted size and time |
| 24, 28 | Head size and time | Second sorted size and time |
| 96 | Artifact digest | Digest of signed first head |
| 128 | Digest of signed head | Digest of signed second head |
| 160 | Bundle checksum | Zeroes for reason 1, digest of response body and signature for reason 2 |
| 192 | Receipt signature | Witness signature |

### Denials

``BAD1`` carries the first failure code at offset 4. The verifier checks
framing, policy, field layout and the first head before mode-specific
checks. Denials are unsigned and grant nothing.

| Code | Meaning |
| ---: | --- |
| 1 | Invalid policy |
| 2 | Invalid frame tag, mode, reserved byte or checksum |
| 3 | Malformed field, padding, path length or signed record |
| 4 | Empty or reused leaf key |
| 5 | Invalid CA signature |
| 6, 7 | Wrong subject or issuer |
| 8 | Invalid certificate lifetime |
| 9 | Entry outside certificate window or after head |
| 10, 11 | Bad artifact signature or wrong digest |
| 12, 13 | Bad log entry signature or broken signed-record link |
| 14, 15, 16 | Bad head signature, time or tree size |
| 17, 18 | Out-of-range index or failed inclusion |
| 19, 20 | Checkpoint rollback or failed consistency |
| 21 | Invalid audit response signature |
| 22 | No conflict |

## Verification limits

All four modules declare zero heap and explicit stack and step limits on
each function. The runner checks one-unit reductions against both code
generation profiles and tests changes to proof-relevant code. Shared
bounds cover the larger requirement, including the memory handlers.
These proofs cover the stated postconditions, invariants and resource
bounds. They do not prove cryptographic security, the honesty of a
log's timestamps or the correctness of the entire protocol. The service
provides no revocation lookup, secure key storage, constant-time guarantee
or secure erasure. The caller must provision trustworthy keys, identities,
clock and checkpoint state and decide how to respond to conflicts.
