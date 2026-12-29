# Verify a signed DNS answer offline

DnsChain checks one pinned question against a root key, two signed
zone delegations and a signed answer. It accepts either a two-address
RRset or an NSEC interval proving the name absent in this profile.
Present two answers together to test for conflicting signed data. A pair
never produces a receipt, even if both signatures verify.

This is a bounded DNSSEC-style teaching format, not a DNS packet parser
or a recursive resolver. The verifier does no network I/O. It relies on
the caller for the anchor, question, time and revocation information.
There is no persistent cache, freshness watermark or conflict history.

## Check an answer and a denial of existence

Run the three shell blocks in order from the repository root after
[bootstrap](../../README.md). Use a separate trusted channel for file
descriptor 3. Never let the sender of the bundle choose the trust input.
The fixtures below use public test keys and must not be trusted elsewhere.

Both fixtures ask for the A records of `z.mail.lab.test.` at time 100.
The root signs the delegation to `test.` and that key signs the delegation
to `lab.test.`. The first leaf statement contains `192.0.2.1` and
`198.51.100.17`. The second replaces the statement and checksum with an
interval from `verylong.aaa.lab.test.` to `a.zz.lab.test.`. Compare `aaa`,
`mail` and `zz` first, not the leftmost labels.

```sh
dc=examples/dnssec_chain
build/blade_rel build --nonfunc --invariants --std "$dc/linux.blade" \
  "$dc/logic.blade" "$dc/service.blade" -o build/chain
build/blade_rel verify build/chain
base64 -d >build/chain.trust <<'TRUST'
RFRBMeFdgyiSMGPoPnkfvLFGRU8nluLIPi0PeKvC5L2a9tI+AAAAZAAAAAAAAAAAAAAAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAAXoEbWFpbANsYWIEdGVzdAAAAAAAAAAAAAAAAAAAAAAAAQAB5Zad3wZ5
VeLd4vzYtN//pkrRg+YXhZYaYXvcgrgG3VY=
TRUST
base64 -d >build/chain.rr <<'ANSWER'
RFFCMURaSTFJxiSJRsyFL9KKn6SSSSMczCfifBGZhSRCF2jpmR/kBwR0ZXN0AAAAAAAAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAAQEDDz6J6u+8SpxCxBURUJXcv15oFVM5ghrA9mpoTdtH/13zHdfoJAin
ZdDJrwNV5r1nweiP477CjsM7JaX9oYHSgk4AAABaAAAAbsTmRezUjhX4AOyuJDiw5tBU21lihpuY
ZkrbOZNtvwW5ExCb7MCQ5QfedIHusgr3jSajU/J7hMqbObJFie9f+QZEWkwxwvJeX17wq4mlP+kc
Tvb8P2wNifCMJUiusKx4et1hJMIDbGFiBHRlc3QAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAEBAw9a
g0HwxNKx/pTvvC0ktcRb48ycbUfZZ/2ho4PGA8e/WPb8GcI/cyNr9VVY2TeOQpWztzgDeCjNkubv
VqXwYwpuAAAAWgAAAG7l2pwo2eHrvHfsiqgZ4s5ISl1KyrqbQOKHhTajRJeNmVnybaP/BSudAklV
drqQS5xYNGy15f/A1+0bTUUjS2cORFJBMcdznTeLLNQHGxink5uKB4wrbPhAZSE96RNrWD0edzYY
AXoEbWFpbANsYWIEdGVzdAAAAAAAAAAAAAAAAAAAAAAAAQABAAAAZAAAAGTAAAIBxjNkEQAAAAAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAABXfRXMHr
YYMjkGikqCiZaSRO9Qo0khHDFZqEOE2vx+/45S4uMy2a27FMZ+59KR0E0cIDgd11vNa8T26YG9zG
CJaccs5WI9i9Ho5qNEMJncWY+EshWihG/9JkWOF4ufrN
ANSWER
head -c 420 build/chain.rr >build/chain.nx
base64 -d >>build/chain.nx <<'NSEC'
RE5FMcdznTeLLNQHGxink5uKB4wrbPhAZSE96RNrWD0edzYYAXoEbWFpbANsYWIEdGVzdAAAAAAA
AAAAAAAAAAAAAAAAAQABAAAAWgAAAGQIdmVyeWxvbmcDYWFhA2xhYgR0ZXN0AAAAAAAAAAAAAAFh
Anp6A2xhYgR0ZXN0AAAAAAAAAAAAAAAAAAAAAAAA7FnpaJHxonsbdBQh3aHedXE2Wh6qziC5dCq0
RbA90OaIiijn5Z0apRghUNsCiJGMXOSrZJxzELb6cZUGaBdeD1x00Du5S1+C4hu7jXx4ub7nTDQT
L4GO9gZ0qyciL8ms
NSEC
for kind in rr nx; do
  build/chain 3<build/chain.trust <build/chain.$kind >build/receipt.$kind
  test "$(wc -c <build/receipt.$kind)" -eq 164
  od -An -v -tx1 -N4 build/receipt.$kind
done
```

Each run exits with status 0 and writes a 164-byte receipt. The first four
bytes are `44 4f 4b 31` (`DOK1`) and `44 4e 58 31` (`DNX1`), respectively.
NXDOMAIN is a verified answer, not a verification error. The positive
statement has inception and expiration both equal to 100. Both boundaries
are inclusive.

## Compare answers to the same question

Append the negative statement to the first bundle in place of its final
checksum. Then repeat with a second copy of the positive statement. Each
pair needs its own checksum. The expected exit status is 1 in both cases.

```sh
for kind in nx rr; do
  head -c 628 build/chain.rr >build/pair
  dd if=build/chain.$kind bs=1 skip=420 count=208 status=none >>build/pair
  if [ "$kind" = nx ]; then
    echo '+c6aZWm7hKIRDnKyvM7u4qZCoMkAcYAdRYO6lSwdEcs=' | base64 -d >>build/pair
  else
    echo 'b9/cVSTpxbjhJPycjLVuxDRYZEP4YQn9et5jII1bCsI=' | base64 -d >>build/pair
  fi
  if build/chain 3<build/chain.trust <build/pair >build/refusal.$kind; then
    exit 1
  else
    test "$?" -eq 1
  fi
done
test "$(wc -c <build/refusal.nx)" -eq 516
od -An -v -tx1 -N4 build/refusal.nx
test "$(wc -c <build/refusal.rr)" -eq 8
od -An -v -tx1 build/refusal.rr
```

The first pair yields a 516-byte evidence record starting with
`44 43 58 31` (`DCX1`). Reversing the statements gives identical bytes.
The second pair yields `44 44 4e 31 00 00 00 11` (`DDN1`, code 17). A
second signature or validity period over the same data is not a conflict.

## Replay without a clock or sockets

```sh
dc=examples/dnssec_chain
build/blade_rel build --nonfunc --invariants --std "$dc/replay.blade" \
  "$dc/logic.blade" "$dc/service.blade" -o build/chain-replay
build/blade_rel verify build/chain-replay
build/chain-replay
```

Replay exits silently with status 0. [replay.blade](replay.blade) checks
768 schedules: 48 scenarios with console transfers limited to 1 through
16 bytes and trusted reads limited to 16 through 1 bytes. They include
short transfers, failed reads and writes, truncated publication, A and
AAAA answers, NSEC ordering, expired and revoked keys, conflicting pairs
and all denial codes. The replay compares exact output bytes, including
any prefix written before an output failure.

The pure checks cover 20,956 malformed frames across the trusted input,
positive answer, negative answer and conflicting pair. They try each
single-bit change, every proper prefix and one extra byte per frame. The
output buffer must remain untouched. Another 624 cases flip the low bit
of each delegation and statement byte in the positive bundle, recompute
the checksum and check the specific denial. Checksums alone are not
proof of authenticity.

## Interface and failure semantics

[logic.blade](logic.blade) exports `verify-answer(anchor, wire, out)`.
Supply an exclusive 516-byte output buffer. The result is the length of
the valid prefix. Zero means no output. Bytes after a nonzero prefix are
unspecified. The core uses only stack storage and caller-provided buffers.

[service.blade](service.blade) reads the trusted input through `Trust` and
the bundle through `Console`, each through EOF. One spare byte detects
overlong input. [linux.blade](linux.blade) binds the reads to descriptors
3 and 0 and the output to descriptor 1. It exits 0 only after writing a
complete receipt. Malformed frames and read errors yield status 1 with no
output. Semantic denials and conflicts yield status 1 with a record.
Output errors also yield status 1 and can leave a prefix. Check the status,
record tag and exact length before consuming any bytes.

The replay uses the same service with two independent `MemHost` states.
All four files declare zero heap and explicit stack and step limits.
The example runner reduces each budgeted function's step and stack limits
and checks the compiler or image verifier rejects the reduction for the
relevant profile. The local proofs cover return ranges, policy predicates,
frame dimensions and loop invariants. They do not prove the cryptography,
the trustworthiness of the clock or the truth of a zone operator's data.

## Binary format

Offsets are zero-based. Integers use big-endian encoding. `H` is SHA-256.
Each frame ends in a 32-byte checksum over all preceding bytes in that
frame. A bad size, tag at the frame boundary, checksum or all-zero root
key fails before any output. There is no trailing data after a checksum.

### Trusted input (140 bytes)

| Offset | Bytes | Field |
| ---: | ---: | --- |
| 0 | 4 | `DTA1` |
| 4 | 32 | Root Ed25519 public key |
| 36 | 4 | Current time in seconds, without serial wraparound |
| 40 | 32 | Blocked public key digest, compared with `H(raw key)` at every level |
| 72 | 36 | Question: name slot, two-byte type (A = 1 or AAAA = 28), two-byte class (IN = 1) |
| 108 | 32 | Checksum |

Use an all-zero blocked digest when no key is listed. A match always
rejects. The trusted digest blocks one key, not a family of keys. The
caller must update the trust input when time or the trust policy changes.

### Names and ordering

A 32-byte name slot holds one to four uncompressed labels followed by a
zero length octet and zero padding. Each label has a one-byte length from
1 through 12 and that many lowercase ASCII letters, decimal digits or
internal hyphens. No case conversion or compression is performed. The
whole name, including the terminator, must fit. The question has three
or four labels and must be strictly below the leaf. Containment compares
whole suffix labels, so `badlab.test.` is not within `lab.test.`.

Compare labels from right to left. Within a label compare unsigned bytes
from left to right, with the shorter prefix first. The length octets do
not participate. If all shared labels agree, the ancestor sorts first.

### Bundle (660 or 868 bytes)

`DQB1` precedes two 208-byte delegations at offsets 4 and 212, followed
by a 208-byte statement at 420, an optional second at 628 and the final
checksum. Every delegation and statement carries an Ed25519 signature
over its first 144 bytes, including the four-byte domain tag. No length
prefix or checksum is included in the signed message.

| Delegation offset | Bytes | Field |
| ---: | ---: | --- |
| 0 | 4 | `DZI1` for the intermediate or `DZL1` for the leaf |
| 4 | 32 | `H(root key)` or `H(complete signed intermediate delegation)` |
| 36 | 32 | Child zone name slot |
| 68 | 4 | Two-byte flags 257, protocol 3, algorithm 15 |
| 72 | 32 | Child Ed25519 public key |
| 104 | 32 | DS-style digest `H(bytes 36..103)`, including name padding |
| 136 | 8 | Four-byte inception and four-byte expiration |
| 144 | 64 | Parent signature |

The intermediate has one label. The two-label leaf must extend it by one
label. Neither child key may be zero, reuse an ancestor key, match the
blocked digest or carry the revoke flag (`0x0080`). Both delegations and
all statements must be valid at the supplied time. No validity interval
wraps. The digest and name encoding are local to this format, not a DS
record to publish in DNS.

| Statement offset | Bytes | Field |
| ---: | ---: | --- |
| 0 | 4 | `DRA1` for an RRset or `DNE1` for NXDOMAIN |
| 4 | 32 | `H(complete signed leaf delegation)` |
| 36 | 36 | Exact trusted question |
| 72 | 8 | Four-byte inception and four-byte expiration |
| 80 | 64 | RRset or NSEC data |
| 144 | 64 | Leaf signature |

An RRset contains exactly two distinct addresses in ascending byte order,
then zero padding. Each address occupies 4 bytes for A or 16 for AAAA.
NSEC data contains the owner and next owner name slots. Both must lie in
the leaf zone, and `owner < query < next owner` must hold strictly. A
next owner below the question could signal an empty nonterminal, so it
is rejected. There is no wraparound interval, wildcard expansion, NODATA,
NSEC3 or support for further delegation cuts. This profile treats the
signed interval as an explicit assertion about this exact question.

### Receipt, conflict and denial

Receipt and conflict records share the same 100-byte prefix: the tag,
`H(trusted input)`, `H(both signed delegations in order)` and
`H(question)`. For `DOK1` and `DNX1`, append `H(the 64 data bytes)` and
`H(the signed statement)`. The receipt does not carry the addresses or
interval in clear. Retain the original data to match the commitment.

For `DCX1`, append both complete signed statements in ascending unsigned
byte order. Both must independently verify against the same chain and
question. Different kinds or different data count as a conflict. A bad
second statement cannot turn the first into evidence. Keep the original
trust input and delegations for independent verification. The output
records themselves are not signed.

A denial is `DDN1` followed by a four-byte reason. The verifier checks the
trusted question and root first, then delegations in order, then statements
in order. Structural and policy checks precede the signature check for
each object. A denial describes a local failure, not a signed accusation.

| Code | Reason |
| ---: | --- |
| 1 | Invalid question name, type or class |
| 2 | Wrong delegation tag or parent commitment |
| 3 | Invalid zone, delegation depth or question outside the leaf |
| 4 | Unsupported key flags, protocol or algorithm |
| 5 | Blocked key or revoke flag |
| 6 | Zero or repeated child key |
| 7 | Child key digest mismatch |
| 8 | Delegation outside its validity interval |
| 9 | Invalid parent signature |
| 10 | Unknown statement kind or wrong leaf commitment |
| 11 | Statement question mismatch |
| 12 | Statement outside its validity interval |
| 13 | Duplicate, unordered or improperly padded addresses |
| 14 | Malformed or out-of-zone NSEC endpoint |
| 15 | Interval does not establish strict non-existence |
| 16 | Invalid leaf signature |
| 17 | Repeated answer kind and data |
