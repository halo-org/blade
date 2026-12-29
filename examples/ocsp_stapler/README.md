# Verify a stapled certificate status offline

Staple checks a signed statement about one certificate at a caller-supplied
time. The issuer can sign directly or authorize a responder to sign on its
behalf. A verified response yields a receipt for `Good`, `Revoked` or
`Unknown`. **A receipt is not permission to use the certificate.** Read the
status before making that decision.

Supply two responses to look for a disagreement. If both verify and their
claims differ, the verifier returns both signed statements in a stable
order. It never chooses a winner or issues a receipt for a pair.

This OCSP-style example uses a fixed binary format, not ASN.1, X.509 or
wire-compatible OCSP. It does not validate certificate chains, fetch
responses, consult a system clock or remember nonces. The caller must
pin the issuer and certificate, supply the current time and responder
revocations, and choose a fresh nonce for each request. Reusing the same
trust input permits replay of the same response.

## Check three responses

Run the three shell blocks in order from the repository root after
[bootstrap](../../README.md). Supply the trusted input on descriptor 3
and the untrusted staple on standard input. Do not let the party supplying
the staple choose the trusted input. These fixtures use public test keys.

The fixtures use serial `00000001000000a5` and the SHA-256 digest of the
ASCII string `public certificate #4294967461` without a newline. Time is
100 and the maximum window is 20 seconds. Each response covers 90 through
110. The issuer signs `Good`. A responder authorized from 80 through 120
signs `Revoked` and `Unknown` under the same grant. The last fixture
reuses the first 148 bytes of the previous one, including that grant.

```sh
q=examples/ocsp_stapler
build/blade_rel build --nonfunc --invariants --std "$q/linux.blade" \
  "$q/logic.blade" "$q/service.blade" -o build/staple
build/blade_rel verify build/staple
base64 -d >build/staple.trust <<'TRUST'
T1RQMTMB8PUh0hc0ftvCIRK1G4Tw2OipKwIWuCdNrSvOdd8OAAAAAQAAAKV/ZYeJsB606BU+vfiL
Tgaxpzsom/TwQH3ofnsWmWramhEiM0RVZneImaq7zN3u/wAAAABkAAAAFAEAAACm95AJ2Zsp/V9a
iaS8rBXpnOOMdYNUCVOp37oNJU0qJwAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAABgnZiVkrbGbmfSVTK5cUVSR4MbxLpLY52VwlHM
EcXpTw==
TRUST
base64 -d >build/staple.good <<'GOOD'
T1NCMQAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAE9TSTGQZBYSPEpFE0IH30aCI/ZQpU+3
EHV0xg4tNX95oMwRUZBkFhI8SkUTQgffRoIj9lClT7cQdXTGDi01f3mgzBFRAAAAAQAAAKV/ZYeJ
sB606BU+vfiLTgaxpzsom/TwQH3ofnsWmWramhEiM0RVZneImaq7zN3u/wAAAABaAAAAbgAAAAAA
AAAA4upzDY5BKBgYrIJr9TYL5CCzgiwuvHY6IR691/N3a4DCEfbEe857qIFShA1weY+Zc+QIHgNf
WHoAFNz8TWpJAxhzfZ2yNe508IkxmVfqKlIcsJEGNEYs1zcdjPA/kekp
GOOD
base64 -d >build/staple.revoked <<'REVOKED'
T1NCMU9SRDGQZBYSPEpFE0IH30aCI/ZQpU+3EHV0xg4tNX95oMwRUYTRDGhywLCLu4udj4GapUiQ
QT3VPJaz6BIpWDNYGjj1AQAAAAAAAFAAAAB45dc/GKw6tG+neYiNLDxwyUR7SS3R663rVi0rMyJk
nsFb+iHZn8CZ1W8MLo11UGg5whx82Ip+UG6VGsVT58LxCU9TRDGQZBYSPEpFE0IH30aCI/ZQpU+3
EHV0xg4tNX95oMwRUZ1E8uHwYVwK1h9NNg3f32gqy7yy/fB15q1IWRBN8TGOAAAAAQAAAKV/ZYeJ
sB606BU+vfiLTgaxpzsom/TwQH3ofnsWmWramhEiM0RVZneImaq7zN3u/wAAAABaAAAAbgEBAAAA
AABLmLW0mW6mBXhdGAsTikM+VpRLoWhgZ745JW1/IjoRRRDEeAv2Xzic8birWIczs7VkkeiJABxI
sYaMKiQUxtizBc/Tt77y9j1KRgS+AsmVRvLXkT9N9Vb+0G8w5hCzx0ys
REVOKED
head -c 148 build/staple.revoked >build/staple.unknown
base64 -d >>build/staple.unknown <<'UNKNOWN'
T1NEMZBkFhI8SkUTQgffRoIj9lClT7cQdXTGDi01f3mgzBFRnUTy4fBhXArWH002Dd/faCrLvLL9
8HXmrUhZEE3xMY4AAAABAAAApX9lh4mwHrToFT69+ItOBrGnOyib9PBAfeh+exaZatqaESIzRFVm
d4iZqrvM3e7/AAAAAFoAAABuAgAAAAAAAAB0Iuoh3ZE1gK77DJaZolW980YReMVcU3yd+fn8dVmt
tGQMiaGq9pFNKmjmU/oXaoX4+lvaS0Ec5jAN8imAq50L0HZwByTcmuok6eWfsA7JDkR2x1dqk2vG
wh8mdBNi2ig=
UNKNOWN
for kind in good revoked unknown; do
  build/staple 3<build/staple.trust <build/staple.$kind >build/receipt.$kind
  test "$(wc -c <build/receipt.$kind)" -eq 148
  od -An -v -tx1 -j76 -N2 build/receipt.$kind
done
```

All three commands exit 0 and write a 148-byte receipt. The two bytes
at offset 76 are the status and reason. Expect `00 00` for `Good`, `01 01`
for `Revoked` with reason 1, and `02 00` for `Unknown`. The revocation
timestamp is 75. A caller requiring a positive status must reject both
`Revoked` and `Unknown`.

## Distinguish a conflict from a duplicate

Replace the checksum of the first staple with a second slot and a new
checksum. First combine `Good` with `Revoked`, then combine `Good` with
itself. Both runs must exit 1.

```sh
for kind in revoked good; do
  head -c 352 build/staple.good >build/pair
  dd if=build/staple.$kind bs=1 skip=4 count=348 status=none >>build/pair
  if [ "$kind" = revoked ]; then
    echo 'urQ5inmpxUALVDYD1VFNuhXTH8KXJd8FOOIbrVfh+Vk=' | base64 -d >>build/pair
  else
    echo 'ngKQOlZ4h5LihZHJK27Gw1lc5vL8O4Bn9SSU/MbZuc8=' | base64 -d >>build/pair
  fi
  if build/staple 3<build/staple.trust <build/pair >build/refusal.$kind; then
    exit 1
  else
    test "$?" -eq 1
  fi
done
test "$(wc -c <build/refusal.revoked)" -eq 764
od -An -v -tx1 -N4 build/refusal.revoked
test "$(wc -c <build/refusal.good)" -eq 8
od -An -v -tx1 build/refusal.good
```

The first pair produces a 764-byte evidence record starting with
`4f 53 58 31` (`OSX1`). Reversing the slots produces identical output.
The duplicate yields `4f 53 4e 31 00 00 00 13` (`OSN1`, code 19).

## Replay without external I/O

```sh
q=examples/ocsp_stapler
build/blade_rel build --nonfunc --invariants --std "$q/replay.blade" \
  "$q/logic.blade" "$q/service.blade" -o build/staple-replay
build/blade_rel verify build/staple-replay
build/staple-replay
```

Replay exits silently with status 0. [replay.blade](replay.blade) runs
896 schedules through the same service using separate `MemHost` states
for untrusted and trusted input. The 56 scenarios run with console
transfers limited to 1 through 16 bytes and trusted reads limited to
16 through 1 bytes. They cover both signing paths, all three statuses,
the time boundaries, each denial code, conflicting claims, failed reads
and writes, and the exact prefix published before output exhaustion.

The replay also checks 22,506 malformed frames. It tries each single-bit
change, every proper prefix and one extra byte on the trust input, both
`Good` fixtures, delegated `Revoked` and `Unknown`, and the mixed pair.
Each must leave the output buffer untouched. Another 1,392 cases flip
the low bit of each slot byte in the two `Good` fixtures and the mixed
pair, recompute the frame checksum and compare the exact denial code.

## Interface and limits

[logic.blade](logic.blade) exports `verify-staple(anchor, wire, out)`.
Supply a 764-byte exclusive output buffer. The return value is the length
of the valid prefix. Zero means no output and no change to the buffer.
Bytes beyond a nonempty prefix are unspecified.

[service.blade](service.blade) reads a trust frame through `Trust` and a
bundle through `Console`, each terminated by EOF. An extra byte of space
in each buffer detects overlong input. [linux.blade](linux.blade) binds
the reads to descriptors 3 and 0 and writes to descriptor 1. A complete
receipt is the only result with exit status 0. A denial or conflict exits
1 with a record. Read errors and malformed frames exit 1 without output.
A write failure can leave a partial record. Check the exit status, tag
and exact length before consuming the output.

All four files use zero heap and declare stack and step limits. The runner
checks that reducing the limits causes compilation or image verification
to fail in the relevant profile. The local proofs cover policy predicates,
return values, dimensions and loop invariants. They do not establish the
security of the cryptography, the accuracy of the clock or the truth of a
signer's claim.

## Binary format

Offsets start at zero. Integers are unsigned and big-endian. Times are
seconds without wraparound. `H` is SHA-256. Each input frame ends with
`H(all preceding bytes of that frame)`. A checksum detects corruption,
not forgery. A wrong size, invalid outer tag, bad checksum or all-zero
issuer key yields no output.

### Trusted input (232 bytes)

| Offset | Bytes | Field |
| ---: | ---: | --- |
| 0 | 4 | `OTP1` |
| 4 | 32 | Raw issuer Ed25519 public key |
| 36 | 8 | Certificate serial |
| 44 | 32 | Digest of the subject certificate |
| 76 | 16 | Request nonce |
| 92 | 4 | Current time |
| 96 | 4 | Maximum response window in seconds |
| 100 | 1 | Number of blocked responder keys, 0 through 3 |
| 101 | 3 | Zero |
| 104 | 96 | Three 32-byte slots for blocked key digests |
| 200 | 32 | Checksum |

Serial, digest, nonce and maximum window must each be nonzero. List
`H(raw responder public key)` values in strictly increasing unsigned byte
order. No listed digest may be zero or equal the issuer key digest. Zero
all unused slots. To stop trusting the issuer, remove the trust input
rather than putting the issuer on the responder list.

### Staple bundle (384 or 732 bytes)

`OSB1` precedes one 348-byte slot at offset 4 and an optional second at
352, then the checksum. Each slot contains a 144-byte grant followed by
a 204-byte response. For a direct signature all grant bytes must be
zero. For a delegated signature the grant is an issuer-signed responder
certificate in this format.

| Grant offset | Bytes | Field |
| ---: | ---: | --- |
| 0 | 4 | `ORD1` |
| 4 | 32 | `H(raw issuer public key)` |
| 36 | 32 | Raw responder Ed25519 public key |
| 68 | 1 | Role, exactly 1 for status signing |
| 69 | 3 | Zero |
| 72 | 4 | Start of authorization |
| 76 | 4 | End of authorization |
| 80 | 64 | Issuer Ed25519 signature over the first 80 grant bytes |

The responder key must be nonzero, distinct from the issuer key and absent
from the blocked list. The authorization must cover both the current time
and the entire response window, including both endpoints.

| Response offset | Bytes | Field |
| ---: | ---: | --- |
| 0 | 4 | `OSI1` for the issuer or `OSD1` for a delegated responder |
| 4 | 32 | `H(raw issuer public key)` |
| 36 | 32 | `H(raw issuer public key)` for direct signing or `H(complete signed grant)` for delegation |
| 68 | 8 | Certificate serial |
| 76 | 32 | Subject certificate digest |
| 108 | 16 | Request nonce |
| 124 | 4 | `this_update` |
| 128 | 4 | `next_update` |
| 132 | 1 | Status: 0 for Good, 1 for Revoked or 2 for Unknown |
| 133 | 1 | Reason |
| 134 | 2 | Zero |
| 136 | 4 | Revocation time |
| 140 | 64 | Signer's Ed25519 signature over the first 140 response bytes |

The serial, digest and nonce must match the trusted input exactly.
Require `this_update <= now <= next_update` and
`next_update - this_update <= maximum window`. For `Revoked`, the reason
is a profile-local code from 1 through 6 and the revocation time must be
between 1 and `this_update` inclusive. Both fields must be zero for
`Good` and `Unknown`.

### Output records

A receipt or evidence record starts with a four-byte tag, then the digest
of the complete trust frame including its checksum, then the digest of the
56 bytes containing the trusted serial, certificate digest and nonce.

- `OSR1` appends response bytes 124 through 139 at offset 68, the digest of
  the complete slot at 84 and the digest of the raw signing key at 116.
- `OSX1` appends both complete slots at offsets 68 and 416 in ascending
  unsigned byte order. Both must independently verify. A different status,
  revocation reason or revocation time counts as disagreement. Differences
  in signer, signature or update window alone do not. The record shows a
  disagreement at the supplied time, not which party is correct.

The output itself is unsigned. Retain the trusted input to recheck the
signed slots in evidence. Retain the original bundle as well to recheck a
receipt.

A denial is `OSN1` followed by a four-byte code. The verifier checks the
trust policy first, then slots in input order. Each delegated grant must
verify before the response is checked. Response fields are checked before
the response signature. A denial reports the first local failure and does
not authenticate any of the rejected fields.

| Code | Reason |
| ---: | --- |
| 1 | Zero serial, certificate digest, nonce or maximum window |
| 2 | Invalid blocked list, count or padding |
| 3 | Invalid inner tag or nonzero grant for direct signing |
| 4 | Issuer digest mismatch |
| 5 | Zero responder key or reuse of issuer key |
| 6 | Invalid responder role or reserved grant bytes |
| 7 | Grant does not cover the current time or response window |
| 8 | Blocked responder key |
| 9 | Invalid issuer signature on grant |
| 10 | Response bound to the wrong signer or grant |
| 11 | Wrong serial |
| 12 | Wrong certificate digest |
| 13 | Wrong request nonce |
| 14 | Response window does not contain the current time |
| 15 | Response window too wide |
| 16 | Unsupported status or nonzero reserved response bytes |
| 17 | Invalid revocation reason or timestamp for this status |
| 18 | Invalid response signature |
| 19 | Both slots make the same claim |
