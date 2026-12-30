# Verify a certificate order after an account key change

At second 996 the issuer signed an order for ``mail.example.test``. The
account pinned in the policy still uses the old key. Can you trust an
order signed with the new one?

The new account key signed a consent record. The old key signed that
record and its signature. Two validators saw the DNS-01 proof for the
**new** key at seconds 986 and 985. The leaf key signed a request for the
same name. At second 1,000 all these checks pass. The verifier signs a
256-byte receipt.

This offline example uses an ACME-inspired binary protocol. It does not
contact a CA, query DNS, make HTTP requests, issue certificates or parse
ACME, JWS, X.509 or PKCS#10. It checks supplied evidence. **Only the
trusted caller may provide the policy on descriptor 3.** In particular,
the order presenter must not choose the clock, nonce state, trust keys
or receipt seed.

## Check the order

Run the three blocks in sequence from the repository root after
``./bootstrap.sh build``. Use a POSIX shell on Linux with GNU coreutils
and gzip. The compressed fixtures contain only public test material.
Never use the example keys or seed outside these tests.

```sh
d=examples/acme_cert_order
build/blade_rel build --nonfunc --invariants --std "$d/linux.blade" \
  "$d/logic.blade" "$d/service.blade" -o build/acme-check
build/blade_rel verify build/acme-check
base64 -d <<'PIN' | gzip -dc >build/acme.pin
H4sIAAAAAAAC/3MM8DFkYGB+AcQKDAwsGxgYGGyYmBkYMmOsmbkNG0/FbOhx/9XlN+nu/4XX2vsm
Zs5SjevItVkTsmOujjb/1E05yXrla6ccump95oeh7McvYX1qLP/SeVcJvF2jfut2Do/gx9SKxNyC
nFS9ktTiEgYsoKNhMWv51GOhG2OaF3yYon02VzbqWs6pa2sSn/I/+XxWSOuu7BrHxOQlrsn/o5ey
L59uuqlx3avsmF5ji9uN+azVYnrFWjUGpXZTRd81W124wP7XckGTlrv6D4WVf1q4XMq8K3euXC8l
1z1d8nDXEs013dldmsUq236kiu439Xsrp/B8z6tCt/mK6z+vFQo6N/3jznVTox+t4zJYFh9Xd3aa
hMjryby57iuc9Xe5pqXXM6ZvMhN3/LlINbHguiLfVTP/HbNcdv8IyC+Xf/3SL3jKFgstRUdDt9mS
3peXn9n8P4NxE+snJnet2cm73jN+kbNLlGQIC7ySufpcveKX3XHNn8sSlz5Lc/i5524hAHL8NxyA
AQAA
PIN
base64 -d <<'ORDER' | gzip -dc >build/acme.order
H4sIAAAAAAAC/wtyDTRkYGJg8A9yMWRiZGDIjLFm5jZsPBWzocf9V5ffpLv/F15r75uYOUs1riPX
Zk3Ijrk62vxTN+Uk65WvnXLoqvWZH4ayH7+E9amx/EvnXSXwdo36rds5PIIfcxMzc/RSKxJzC3JS
9UpSi0sYUMH61KdLzWYVH5e1LvuceX2zT9W0yYun744r4y3+JuzKMaGieu+N169nOAdPY7Quyvmx
3sPD0uaH2ffdQheXGSbF3Fv7qmuG66T2NRPM5sbve8UcuH5u341JvPyXFh6b/svgw03ZFsEdq/py
rE8W/955omXVaSuDf1+FEn7GfHVxe/w0LfZz7gzGueV3stMiDmbp/gi9u9Pr4ZGM/kf7mSeKuAm3
5QT9Zrj/5vWXo/6eYn6HTb84yl9NO/lc6tr2dTM+/+t/Gr05OtHtPt8979RfrwTmJnlE9Z8QtPGM
N+5fukb07mMOrdfV3PKWu68/3dXBssBkulHd6Tun2ZxVHD4ubY1bL9B2gfHG3Y4j6pIczsFBhj2r
Pb6npHibz/NLn1Zhr/5DPC3zEGMYl9Ii1+y5Er7v/xMKQ0Jh1KzW3/QzrqwqYB1L88Lrdv9V9wc3
MF857BUQb3YjgkFR/9D+/SrnK65uk0nQWuF34e+RhfOjrnvIH7m1TrJmsnvEBE7P4GBDRgZgomBg
fkIoPRBy69a6FQfbZ99S8pv+6ugj7db5uzl49/wNy+CtTDdaLz9B6wAhv9x6KLxWYren3NN7X+/8
atrWkLDHaL34llqBB8f+7+vaZLxHZp3/bulpO75wNO823TMn833r5Q125WU610U++225sSrF7cKM
2xrF79o+r9k+yyNzv+W/UtXnK6Nszu3/LuPBbPP4J3eYo48hIzPYr7cGu19VbmsqdPwTX7BS+t7F
SUf3uE1i65dO06p4pG24cqrbf31hi+rXClNeyNclNT2USxUUUe5YvjboXOGSVUlVl45LOZxgBPuV
EezXm4Pdr903Z5nIMq3WnieSunrS6sOL0k9O2z53xeutJmXXVPexvDmStbYqfVeL2HnRHWUnCiaa
9lxckTnh/GZzlU3Hc8K/qKxhZhhBYO+0LLtDXPxcTrXpj1ySVIRTLdq57ug5PdHKE5ryqP5zPQBV
EYOo7AUAAA==
ORDER
build/acme-check 3<build/acme.pin <build/acme.order >build/acme.order.out
echo 'dd25c589aa4d910c761fad57f619798edd3c8efc1dde53ff0fc097bfb90f9ac6  build/acme.order.out' | sha256sum -c --status
od -An -tx1 -N8 build/acme.order.out
```

The checksum covers the complete output. The first eight bytes are
``41 43 4d 31 00 02 01 02``. They identify an ``ACM1`` receipt for an
order with two validators, DNS-01 and an account rollover.

## Reject a stale proof and check two conflicts

The first input below has valid signatures. One validator observed the
proof at second 939, one second outside the 60-second limit. Expect exit
1 and an eight-byte ``BAD1`` denial ending in ``16`` hex (code 22).

The next input contains two conflicting issuance records. The same CA
signed for different leaf keys. The final input shows one validator
signing both success and failure for the same challenge. Both audits
exit 2 with signed ``CON1`` witnesses. The fifth byte is 1 for the CA
and 2 for the validator. Neither result authorizes issuance.

```sh
base64 -d <<'LATE' | gzip -dc >build/acme.late
H4sIAAAAAAAC/wtyDTRkYGJg8A9yMWRiZGDIjLFm5jZsPBWzocf9V5ffpLv/F15r75uYOUs1riPX
Zk3Ijrk62vxTN+Uk65WvnXLoqvWZH4ayH7+E9amx/EvnXSXwdo36rds5PIIfcxMzc/RSKxJzC3JS
9UpSi0sYUMH61KdLzWYVH5e1LvuceX2zT9W0yYun744r4y3+JuzKMaGieu+N169nOAdPY7Quyvmx
3sPD0uaH2ffdQheXGSbF3Fv7qmuG66T2NRPM5sbve8UcuH5u341JvPyXFh6b/svgw03ZFsEdq/py
rE8W/955omXVaSuDf1+FEn7GfHVxe/w0LfZz7gzGueV3stMiDmbp/gi9u9Pr4ZGM/kf7mSeKuAm3
5QT9Zrj/5vWXo/6eYn6HTb84yl9NO/lc6tr2dTM+/+t/Gr05OtHtPt8979RfrwTmJnlE9Z8QtPGM
N+5fukb07mMOrdfV3PKWu68/3dXBssBkulHd6Tun2ZxVHD4ubY1bL9B2gfHG3Y4j6pIczsFBhj2r
Pb6npHibz/NLn1Zhr/5DPC3zEGMYl9Ii1+y5Er7v/xMKQ0Jh1KzW3/QzrqwqYB1L88Lrdv9V9wc3
MF857BUQb3YjgkFR/9D+/SrnK65uk0nQWuF34e+RhfOjrnvIH7m1TrJmsnvEBE7P4GBDRgZgomBg
fkIoPRBy69a6FQfbZ99S8pv+6ugj7db5uzl49/wNy+CtTDdaLz9B6wAhv9x6KLxWYren3NN7X+/8
atrWkLDHaL34llqBB8f+7+vaZLxHZp3/bulpO75wNO823TMn833r5Q125WU610U++225sSrF7cKM
2xrF79o+r9k+yyNzv+W/UtXnK6Nszu3/LuPBbPP4J3eYo48hIzPYr6sHu19FIrZm8/Yy7ylirGRP
W/FulWy86N0392L/nd8Zz5DGu/zfEwaRhZPDBae/X55qZCaseHlmTtnCPS4pWz9oSFxN0DvACfYr
I9ivNwe7X7tvzjKRZVqtPU8kdfWk1YcXpZ+ctn3uitdbTcquqe5jeXMka21V+q4WsfOiO8pOFEw0
7bm4InPC+c3mKpuO54R/UVnDzDCCwH8xX76WDRo1zs5RIfW5vR9n5q7M18t8nf6pn72R6+WZWQA+
yyb67AUAAA==
LATE
if build/acme-check 3<build/acme.pin <build/acme.late >build/acme.late.out; then
  exit 1
else
  test "$?" -eq 1
fi
echo '3aaa4fe5d75756554b4c7ee850160756be4b6fec89d80b1b4ed11f6480597f51  build/acme.late.out' | sha256sum -c --status
od -An -tx1 -N8 build/acme.late.out
base64 -d <<'ISSUANCE' | gzip -dc >build/acme.issuance
H4sIAAAAAAAC/wtyDTRkZBgFowATeAYHA9MGKHUwP4nZ0OP+q8tv0t3/C6+1903MnKUa15FrsyZk
x1wdbf6pm3JyEzNz9FIrEnMLclL1SlKLS9DM2lq34mD77FtKftNfHX2k3Tp/Nwfvnr9hGbyV6Ubr
5SdoHajee+P16xnOwdMYrYtyfqz38LC0+WH2fbfQxWWGSTH31r669VB4rcRuT7mn977e+dW0rSFh
j9F68S21Ag+O/d/Xtcl4j8w6/93S03Z84WjebbpnTub71ssb7MrLdK6LfPbbcmNVituFGbc1it+1
fV6zfZZH5n7Lf6Wqz1dG2Zzb/13Gg9nm8U9uJL8+pbVflwt6GDlvtEk03z/fl3Oh9hFfV4a/FXan
WH4KpRZY8RdmEPJr2LVG0xgjl2zXWzJ7L3z1V7t7dlXaj4Of9/YtbLZIu+hX+vvkqwNdUqorAwLu
xtzmOvv1WPSj2bN+V7MrvWAz5q99zzeasocn8Nncs77/QxRH9pMHjA7GH5awZLTdS698Lish8l5I
Lu6/CACpSIxa7AUAAA==
ISSUANCE
if build/acme-check 3<build/acme.pin <build/acme.issuance >build/acme.issuance.out; then
  exit 1
else
  test "$?" -eq 2
fi
echo '255c2aa37f156a115f39163816dd1e7538a43ec7239ec9dd8640670a029a039d  build/acme.issuance.out' | sha256sum -c --status
od -An -tx1 -N8 build/acme.issuance.out
base64 -d <<'VOTES' | gzip -dc >build/acme.votes
H4sIAAAAAAAC/wtyDTRkYhgFowAThDn6GDIyMQJZzE9iNvS4/+rym3T3/8Jr7X0TM2epxnXk2qwJ
2TFXR5t/6qac3MTMHL3UisTcgpxUvZLU4hI0s7bWrTjYPvuWkt/0V0cfabfO383Bu+dvWAZvZbrR
evkJWgeq9954/XqGc/A0RuuinB/rPTwsbX6Yfd8tdHGZYVLMvbWvbj0UXiux21Pu6b2vd341bWtI
2GO0XnxLrcCDY//3dW0y3hOqmL3rUhvXrznlcV+e5hZlluvfnBSac/SZ8LOvJmue7/ooufCD+Ke9
nLJLaj1XSzhYnW9KVZj9x1ZxFteN2yu1yp8wQvwKcinzg8Hu19ZJFRYiK+NLe+fpzbhREDD74DuW
mHttBh2yxZsS5nMc+6txp0B5isEWJa0I56l/J2gXz92yXqXXKkRef0N/6cJj5uyjKXt4gqWT7Geq
x9y88Ebm3EUpfo3znCGLoyQuJGdVaOj1P31XJgwAh7S1hewFAAA=
VOTES
if build/acme-check 3<build/acme.pin <build/acme.votes >build/acme.votes.out; then
  exit 1
else
  test "$?" -eq 2
fi
echo '0b7be9d49173557bc27410d31c39b01e4345d15fede4618eced06726aa987725  build/acme.votes.out' | sha256sum -c --status
od -An -tx1 -N8 build/acme.votes.out
```

## Replay in memory

```sh
d=examples/acme_cert_order
build/blade_rel build --nonfunc --invariants --std "$d/replay.blade" \
  "$d/logic.blade" "$d/service.blade" -o build/acme-replay
build/blade_rel verify build/acme-replay
build/acme-replay
```

Replay exits silently with status 0. Two memory hosts drive the same
service through 2,159 schedules. There are 221 named cases, all 1,900
shorter stream lengths, two oversized streams and 36 chunking, fault
and partial output schedules. Named cases cover registration, reuse,
rollover, both challenge methods, validity endpoints, CAA restrictions,
repeated validator keys, stale or mismatched approvals, subject changes,
spent nonces and both orders of conflicting evidence.

Direct calls flip each of the 15,200 input bits, try every shorter input
and a byte too many, and check 257 incorrect output sizes. Those bit
flips exercise the framing and policy checksums. The named fixtures
also include changed bodies with fresh signatures and checksums, so a
valid signature alone cannot pass a policy or binding check.

## Calling the verifier

``logic.blade`` exports the pure function ``evaluate``. Pass a 384-byte
policy, a 1,516-byte request and a writable 256-byte buffer. It returns
256 for a signed result, 8 for a denial and 0 for wrong lengths or a
signing failure. Use only the indicated prefix.

``service.blade`` receives the policy through ``Trust`` and the request
through ``Console``. ``linux.blade`` reads them from descriptor 3 and
standard input respectively. End each stream immediately after its
record. Close pipe writers so the service can observe EOF. The process
handles one pair of records and writes to standard output.

| Exit | Output | Meaning |
| ---: | --- | --- |
| 0 | 256 bytes, ``ACM1`` | Accepted order |
| 1 | 8 bytes, ``BAD1`` | Rejected order or no evidence of conflict |
| 1 | Empty or partial | Wrong length, signing failure or I/O failure |
| 2 | 256 bytes, ``CON1`` | Signed conflict witness |

The service retries positive short transfers. It fails on a negative
result or a stalled write. A broken pipe can also terminate the process.
Discard incomplete records. Before acting on a receipt, check its exit
status, length, tag, commitments and signature under a separately pinned
receipt public key. A correctly signed conflict is not a receipt.

**Nonce state belongs to the caller.** Reserve an unpredictable nonce
for one order. Serialize requests against that reservation. Before using
a successful result, atomically mark the nonce spent and install the
accepted account key. A second invocation with the same unspent policy
can return the same receipt. The verifier neither stores state nor checks
a system clock.

## Encoding

Offsets are zero-based. Times are unsigned big-endian 32-bit seconds on
one caller-defined epoch. Tags are four ASCII bytes. ``H`` means SHA-256,
``||`` joins raw bytes, and ranges written ``[start,end)`` exclude the end.
Public keys, seeds and hashes occupy 32 bytes. A signed record contains
its body followed by a 64-byte Ed25519 signature over that body, including
its tag. All reserved bytes and unused slots must be zero.

A name occupies 32 bytes, padded on the right with zeroes. A full-width
name has no terminator. Each dot-separated label is nonempty, uses only
lowercase ASCII letters, digits and internal hyphens, and starts and ends
with a letter or digit. No normalization, trailing dot or wildcard is
allowed. A permitted name equals the suffix or ends in a dot followed by
the suffix. The name must match exactly across the signed records.

### Policy on descriptor 3

| Offset | Contents |
| ---: | --- |
| 0 | ``APL1`` |
| 4, 8, 12 | Current time and inclusive start and end of the issuance window |
| 16 | Maximum challenge age in seconds, 1 to 3,600 |
| 20 | Required validator count, byte 2 or 3 |
| 21 | CAA method mask byte, value 1 permits DNS-01 and 2 permits HTTP-01 |
| 22, 23 | Nonce state byte (0 available, 1 spent) and a reserved byte |
| 24, 32, 48 | Account ID (8 bytes), order ID (16), nonce (16) |
| 64, 96 | Challenge token and allowed domain suffix |
| 128 | CA public key |
| 160, 192, 224 | Validator public keys for slots 1, 2 and 3 |
| 256 | Previous account public key, zeroes for a new account |
| 288 | CAA issuer commitment |
| 320 | Private receipt seed |
| 352 | ``H(policy[0,352))`` |

The current time must lie in the issuance window. The start is positive.
IDs, token, nonce, seed, issuer commitment and authority keys must be
nonzero. The CA, validators, prior account if present and derived receipt
key must be distinct. The caller authenticates the CAA policy separately.
For acceptance, the issuer commitment must equal ``H(CA public key)`` and
the mask must permit the chosen method. Mask 3 permits both, 0 neither.
Checksums detect accidental changes. They do not authenticate the policy.

### Request on standard input

| Offset | Contents |
| ---: | --- |
| 0 | ``REQ1`` |
| 4 | Mode byte: 0 order, 1 CA audit, 2 validator audit |
| 5 | Count byte for validator slots in use |
| 6 | Two reserved bytes |
| 8 | Signed order, 240 bytes |
| 248 | Inner and outer rollover signatures, 128 bytes |
| 376 | Signed certificate signing request (CSR), 164 bytes |
| 540 | Signed CA issuance, 236 bytes |
| 776, 1,012, 1,248 | Three signed validator slots, 236 bytes each |
| 1,484 | ``H(request[0,1484))`` |

In order mode the active account signs the 176-byte order body:

| Offset within body | Contents |
| ---: | --- |
| 0 | ``ORD1`` |
| 4, 5 | Action byte (0 register, 1 reuse, 2 roll over) and challenge byte (1 DNS-01, 2 HTTP-01) |
| 6 | Two reserved bytes |
| 8, 16, 32, 48 | Account ID, order ID, nonce and token exactly as pinned |
| 80 | Domain name |
| 112, 144 | Active account and leaf public keys |

The two keys must be distinct, nonzero and separate from the CA,
validators and receipt key. The leaf must also differ from the prior
account. Registration needs an empty prior slot. Reuse needs an exact
key match. Both leave the rollover signatures empty.

Rollover requires a nonempty prior slot and a different active key. Let
``D = H(order body)``. The new key signs the following 108-byte inner body:

    ROT1 || account ID || H(prior key) || new key || D

The prior key signs ``OLD1 || inner body || inner signature``. Only the two
signatures travel in the rollover slot. The verifier reconstructs both
messages. The leaf key must separately sign the 100-byte CSR body
``CSR1 || D || domain || leaf key`` as proof of possession.

### Issuance and validator evidence

The CA and validators sign the following 172-byte body under their own
keys. Offsets are relative to that body.

| Offset | Contents |
| ---: | --- |
| 0 | ``ISS1`` for the CA or ``VAL1`` for a validator |
| 4, 5 | Challenge byte and signer slot byte (0 CA, 1 to 3 validator) |
| 6, 7 | Verdict byte (0 failure, 1 success) and reserved byte |
| 8 | Issuance time or observation time |
| 12, 28 | Order ID and nonce |
| 44 | Domain name |
| 76 | Key authorization digest ``H(token || H(active account key))`` |
| 108 | Leaf key |
| 140 | Context digest ``H(order body[0,144))`` |

The thumbprint is the hash of the raw active key, not a textual key or
its prior value. The context covers the entire order body except the
leaf, which the signer binds separately. This makes conflicting leaf
assignments comparable without removing the leaf from either signature.

The CA must record success inside the issuance window, no later than
now. Supply at least the threshold and at most three votes in the first
slots. The verifier checks **every** supplied vote. Each must come from a
different validator and report success. The observation must be positive,
no later than issuance, and no older than the maximum age at the policy
clock. Exact endpoints count. DNS-01 and HTTP-01 use the same digest in
this protocol. Votes for a different method cannot complete the quorum.

### Auditing two signatures

Audit mode requires count zero. Put two signed evidence records at 540
and 776. Leave the other slots zero. Both signatures must verify for the
same pinned signer. Both records must match the pinned order and nonce,
use an allowed name and carry nonzero leaf, authorization and context
fields. Times must be positive and no later than now. CA times must also
lie in the issuance window.

The two records must agree on the challenge method, name, authorization
and context. A CA conflict requires different leaf keys. A validator
conflict requires the same leaf key and opposite verdicts. Different
times alone are not evidence. Audit checks signed statements against
each other, not an accompanying order. It does not rederive the two
digests or apply the CAA mask, issuer commitment, vote freshness or
unspent requirement. A spent nonce can still identify a conflict.

### Signed output

The receipt key signs bytes ``[0,192)``. The signature starts at 192. For
a witness, hash each 172-byte evidence body **without** its signature.
Require different hashes and sort them in unsigned byte order. Reversing
the signed inputs produces the same witness. Retain both signed records
and the public policy fields for independent inspection.

| Offset | Receipt | Witness |
| ---: | --- | --- |
| 0 | ``ACM1`` | ``CON1`` |
| 4, 5 | Mode 0 and vote count | Mode 1 or 2 and count 0 |
| 6, 7 | Challenge and action bytes | Challenge and signer slot bytes |
| 8, 12 | Clock and four zero bytes | Same |
| 16 | Order ID | Same |
| 32 | ``H(policy[0,320))``, excluding seed and checksum | Same |
| 64 | CA public key | Conflicting signer key |
| 96, 128 | Active account key and leaf key | Lower and higher body hashes |
| 160 | Request checksum | Shared context digest |

### Unsigned denials

``BAD1`` contains a big-endian 32-bit reason at offset 4. Checks stop at
the first failure. The envelope checksum precedes policy validation.

| Code | Reason |
| ---: | --- |
| 1, 2, 3 | Invalid policy, frame or record shape |
| 4, 5, 6 | Invalid evidence time, disallowed issuer or method, invalid or out-of-scope name |
| 7, 8, 9 | Wrong account or order ID, mismatched nonce, spent nonce |
| 10, 11 | Invalid key separation or account transition |
| 12, 13, 14 | Bad inner consent, outer authorization or account signature |
| 15, 16 | Bad CSR signature or CSR binding |
| 17, 18, 19 | Too few votes, bad validator signature or bad CA signature |
| 20, 21 | Wrong evidence binding or token authorization |
| 22, 23, 24 | Stale or post-issuance vote, negative vote or repeated signer |
| 25 | No qualifying conflict |

## What the checks establish

All four modules declare zero heap and explicit stack and step bounds.
The runner cuts budgets by one and checks body changes against local
contracts in both compiler profiles. The service bounds cover both Linux
and memory handlers. Proofs concern the stated postconditions, loop
invariants and resource bounds. They do not establish cryptographic
security, end-to-end protocol correctness or the honesty and independence
of validators. The caller must provision trustworthy data and protect
the receipt seed. The service does not promise constant-time execution,
secure storage, key erasure or revocation checks.
