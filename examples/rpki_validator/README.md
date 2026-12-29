# Check a route origin against a signed snapshot

Does the holder of an address block authorize this autonomous system to
originate this prefix? `Rpki` answers that question offline. It checks a
chain of resource grants, one revocation list per issuer and up to three
route origin authorizations (ROAs). The 160-byte receipt includes the
validated ROA payloads (VRPs), the route verdict and any conflicting
claims. **Exit status 0 means the check ran, not that the route is valid.**
Inspect byte 4 of the receipt.

This example uses a small, fixed binary format and Ed25519 signatures.
It models the coverage and origin checks in RFC 6811. It does not parse
BGP, X.509, CMS or real RPKI repository objects. It makes no network
requests, performs no path validation beyond the resource grants below
and never modifies a routing table. An overlap can be intentional. A
conflict alone does not establish that someone hijacked a route.

## Check an announcement

Run the three shell blocks in order from the repository root after
[bootstrap](../../README.md). The fixtures use public test keys and
documentation addresses. Descriptor 3 supplies trust policy. Standard
input supplies a snapshot and one announcement. Keep these inputs
separate: a party that supplies the snapshot must not choose the anchor,
manifest or time.

At time 100 in epoch 77, the regional registry delegates to two successive
authorities. For IPv4 the grant narrows from `192.0.2.0/24` to `/25` and
then `/26`. For IPv6 it narrows from `2001:db8::/32` to `/35` and then
`/40`. The last authority signs these claims:

| Serial | Origin | Prefix | Longest allowed announcement |
| ---: | ---: | --- | ---: |
| 41 | AS64496 | `192.0.2.0/26` | 28 |
| 43 | AS64497 | `192.0.2.32/27` | 30 |
| 47 | AS64498 | `2001:db8:1::/48` | 64 |

```sh
d=examples/rpki_validator
build/blade_rel build --nonfunc --invariants --std "$d/linux.blade" \
  "$d/logic.blade" "$d/service.blade" -o build/rpki
build/blade_rel verify build/rpki
base64 -d >build/rpki.trust <<'TRUST'
UlRBMQAAAGQAAABNAgAAAAAAAAAAAADc0MaboEIHX0rJ1sSLl291v4jqBMPLth7VpZn7USjE5OUE
GBgAwAACAAAAAAAAAAAAAAAAAAYgIAAgAQ24AAAAAAAAAAAAAAAANhq+TtL7STZ4pZIh23bouMyp
/gYURiur/8qsIH1FPeznqDNLd4lUl3TjIrB1ln+C46JdfjD+z8vfUIGPjjmjww==
TRUST
base64 -d >build/rpki.full <<'FULL'
UlBTMQIDAABSQ0ExAAAATQAAAAsBAAAAAAAACgAAANKADg7VNSnqD+GG+SmoLzVbtbrqupzozAaw
AYlpCCUSTwQZGQDAAAIAAAAAAAAAAAAAAAAABiMjACABDbgAAAAAAAAAAAAAAAD6tpWNbF0EbyJU
q7GIX/j1u/i9mJ6xCfb1AXUV067RlAWTcbarz2bmk1AVZHMRen39eOn2g7kDUEkpl3VKoAgFUkNB
MQAAAE0AAAAMAAAAAAAAABQAAADIo0fDOy3Ji9N3SJZfPO/rd/gOZqJgqmT4bsHQ3+8AvNEEGhoA
wAACAAAAAAAAAAAAAAAAAAYoKAAgAQ24AAAAAAAAAAAAAAAAO9UianaRw8kGRMF8A5HovkJWsy2T
PNdk84+L+PckxNrETLy2I6lnaTi2LUJCVwnbCgDXKWoQUP0eh8wyVXpeB1JDTDEAAABNAAAAHgAA
AKADAAAAAAAAAQAAAAMAAABiBj9YV1op3gxnW74jWFRzunMUupcl3VdzvHLCYX8048qJSP5jmw+D
StSkIwwL9Wn+GoQkJteM+VUIfC0Knw1KC1JDTDEAAABNAAAAHwAAAJ8DAAAAAAAAAQAAAAMAAABi
fcHSSdoz8KZGbdE9pZcisGDs6IUL7ElIPao3K7hSYTrYrGVInWplJTccQH9/2FKuR6/3LRNgIToi
IWKqKsaXAFJDTDEAAABNAAAAIAAAAJ4DAAAAAAAAAQAAAAMAAABi0TiK9n1yTHBTAAczDsjat7+7
aBMOR7repISarXzjBDH6PLOWKn/AJUVE+wV2MCZqYMwLu8ZOqAsmn3FpTLO4CVJPQTEAAABNAAAA
KQAAACgAAACWAAD78AQaHADAAAIAAAAAAAAAAAAAAAAARcPcGBA+gp6Q/8qGBf3NDaVkQ/Bnv2nN
NklwHyl3jP+kp65SaRMb1eCs7LAus7bHW+kK361R/eI+2KZVn6R9CFJPQTEAAABNAAAAKwAAACgA
AACWAAD78QQbHgDAAAIgAAAAAAAAAAAAAAAA8mAW2n1VVMbquYUD+vpON+85Tz9qG1rrq+/SIe68
jkoT/O+W+NyGApQsBHObOzofhaACKW/drM4l0IYqKF/eDlJPQTEAAABNAAAALwAAACgAAACWAAD7
8gYwQAAgAQ24AAEAAAAAAAAAAAAA0QRxp0FI3h6DHGDX0/dcTnzZN5CeU5HI0dr4LGTJPfYZaJWr
KR2UwSXqWNXGgNIme/eqGwAe1WW/1xlQZB37CgAA+/AEGxsAwAACIAAAAAAAAAAAAAAAACqXsKgZ
vxg/p5dKlx0GdxnNBKljPNW0uI11KXayZ0id
FULL
build/rpki 3<build/rpki.trust <build/rpki.full >build/valid
test "$(wc -c <build/valid)" -eq 160
od -An -v -tx1 -N10 build/valid
```

Expect `52 4f 56 31 00 01 01 02 03 02`. The first four bytes spell `ROV1`.
The verdict is `00` (Valid): serial 41 authorizes AS64496 to originate
`192.0.2.32/27`. The witness is row 1. Rows 1 and 2 also authorize different
origins on overlapping prefixes. The cache contains three rows, and row 2
is the first overlapping authorization for another origin. The warning
does not cancel the match.

## Distinguish a route verdict from a rejected snapshot

Keep the snapshot and change just the announcement and its framing
checksum. Then replace the registry's revocation list with a signed list
that revokes the first delegation, serial 11. The second trust file pins
this alternate snapshot. The two fixtures represent separate decisions,
not an update protocol.

```sh
head -c 940 build/rpki.full >build/rpki.alien
echo 'AAD79AQbGwDAAAIgAAAAAAAAAAAAAAAAzOoOLTEjpgnOSCUteVscahAovNZUJVCV3gpB6rvKsbQ=' | base64 -d >>build/rpki.alien
head -c 940 build/rpki.full >build/rpki.long
echo 'AAD78AQeHgDAAAIkAAAAAAAAAAAAAAAAmRCiHml5JUdW/kQOzXmwYYtdIx17CezwgwZ+lUwc4UQ=' | base64 -d >>build/rpki.long
head -c 940 build/rpki.full >build/rpki.absent
echo 'AAD78AQZGQDAAAIAAAAAAAAAAAAAAAAAHdAe6JLQdTN+TSG7/oZw9Y1AqiYG7HFEzpGVssakZWk=' | base64 -d >>build/rpki.absent
for kind in alien long absent; do
  build/rpki 3<build/rpki.trust <build/rpki.$kind >build/verdict
  test "$(wc -c <build/verdict)" -eq 160
  od -An -v -tx1 -j4 -N6 build/verdict
done
head -c 96 build/rpki.trust >build/withdrawn.trust
base64 -d >>build/withdrawn.trust <<'PIN'
LaNMVz+Qh478lUJM6Yalp8OL9u3yqSLWA+xaqAa1Zd81ujicheu1mGirfAmGVX7ps+o3CIf0mj+N
Rm1LwXRuoQ==
PIN
head -c 328 build/rpki.full >build/withdrawn
base64 -d >>build/withdrawn <<'LIST'
UkNMMQAAAE0AAAAeAAAAoAEAAAAAAAALAAAAAAAAAAAP+h1YyCcpKjM7sdpD9ST7jOgfIagPAYYq
Ma3/2zBbxOysUEQS0qrnGaDcl5yFarga5ODXJNOQIGsMSq6OjdAC
LIST
dd if=build/rpki.full bs=1 skip=424 count=540 status=none >>build/withdrawn
echo 'pYXM/K8a8s7WDEFqvnwaow/PqLRDyDL1mHV02XoV5kQ=' | base64 -d >>build/withdrawn
if build/rpki 3<build/withdrawn.trust <build/withdrawn >build/denial; then
  exit 1
else
  test "$?" -eq 1
fi
test "$(wc -c <build/denial)" -eq 8
od -An -v -tx1 build/denial
```

The first three lines show receipt bytes 4 through 9. The final line is
an entire denial.

| Bytes | Meaning |
| --- | --- |
| `01 01 01 02 03 01` | Invalid_ASN: neither covering row authorizes AS64500. |
| `02 01 01 02 03 01` | Invalid_Length: AS64496 announces `192.0.2.36/30` but row 1 allows at most `/28`. |
| `03 00 01 02 03 02` | NotFound: neither IPv4 row covers the broader `192.0.2.0/25`. |
| `44 45 4e 31 00 00 00 09` | The first grant is revoked. No route verdict or cache is available. |

## Replay without Linux I/O

```sh
d=examples/rpki_validator
build/blade_rel build --nonfunc --invariants --std "$d/replay.blade" \
  "$d/logic.blade" "$d/service.blade" -o build/rpki-replay
build/blade_rel verify build/rpki-replay
build/rpki-replay
```

Replay exits silently with status 0. The memory host runs 1,247 schedules:
61 signed scenarios, eight edits to signatures with fresh framing checksums,
20 short-transfer and fault scenarios, and 1,158 truncated or oversized
inputs. The replay checks both input positions and the exact output,
including the visible prefix of an interrupted write. It also calls the
pure core with 10,406 framing errors: every proper prefix, every single-bit
change and one trailing byte on each input. All 160 insufficient output
capacities leave the destination intact.

## Trust boundary and API

[logic.blade](logic.blade) exports `evaluate(setup, wire, out)`. Give it
separate buffers of 160, 996 and 160 bytes. Its return value is the number
of output bytes to read:

- **0:** wrong buffer size, magic or framing checksum. Nothing is written.
- **8:** a well-framed input fails validation. Only these eight bytes change.
- **160:** a complete receipt, including for an invalid or unknown route.

[service.blade](service.blade) reads one policy through `Trust` and one
request through `Console`. It requires EOF on each. [linux.blade](linux.blade)
maps those effects to descriptor 3 and standard input, and writes the
result to standard output. The service retries short transfers, rejects
impossible counts and treats a stalled write as failure. Status 1 means
denial, framing error or I/O failure. A failed write can leave a prefix;
never use a partial record. [replay.blade](replay.blade) supplies both
effects from memory. All four modules use zero heap.

The caller pins the registry's public key and resources, selects a current
epoch and manifest, and supplies the verification time. The verifier does
not remember prior epochs. Supplying an old policy can make an old snapshot
acceptable again. The framing digests catch accidental corruption, not
substitution. The snapshot is authenticated by the policy pin and the
signatures. The announcement is an observation, not a signed statement.

## Binary format

Offsets start at zero. Integers are unsigned and big-endian. Tags are four
ASCII bytes. A word is four bytes. Times are seconds on one caller-defined
clock. Intervals include their start and exclude their end. An issuer's
interval must contain the entire interval of each object it signs. Every
active object must be live at the verification time.

A **prefix** occupies 20 bytes: family (4 or 6), prefix length, maximum
length, a zero byte and a 16-byte network address. IPv4 occupies the first
four address bytes followed by twelve zeros. Host bits must be zero. For a
grant or announcement, the maximum equals the prefix length. A ROA may
raise it, but not beyond 32 or 128. A resource pair contains one IPv4 and
one IPv6 prefix in that order. ASNs range from 1 through 4,294,967,294 in
this profile. Serial numbers and epochs are nonzero words.

### Trusted policy, 160 bytes

| Offset | Bytes | Field |
| ---: | ---: | --- |
| 0 | 4 | `RTA1` |
| 4 | 8 | Verification time and epoch |
| 12 | 4 | Maximum CA hops (0 to 2), then three zeros |
| 16 | 8 | Registry start and end |
| 24 | 32 | Registry Ed25519 public key |
| 56 | 40 | Registry resource pair |
| 96 | 32 | SHA-256 of the canonical 940-byte snapshot |
| 128 | 32 | SHA-256 of bytes 0 through 127 |

### Request, 996 bytes

| Offset | Bytes | Field |
| ---: | ---: | --- |
| 0 | 8 | `RPS1`, CA depth, ROA count (1 to 3), two zeros |
| 8 | 320 | Two CA certificate slots, starting at the registry's child |
| 328 | 288 | Three CRL slots, starting with the registry's list |
| 616 | 324 | Three ROA slots |
| 940 | 24 | Announcement: origin ASN word and prefix |
| 964 | 32 | SHA-256 of bytes 0 through 963 in received order |

Use consecutive slots from the front and zero every unused byte. Depth zero
means the registry signs the ROAs. Depth `d` requires `d` certificates and
`d + 1` certificate revocation lists (CRLs). Each active slot ends with a
64-byte Ed25519 signature on all preceding bytes **in that slot**, including
the tag and epoch. All epochs must match the policy.

- **CA certificate, 160 bytes:** `RCA1`, epoch, serial, remaining depth byte,
  three zeros, start, end, public key and resource pair, then the signature.
  The parent signs. Remaining depth must decrease and still accommodate the
  rest of this chain. Keys cannot be zero or repeat on the path. Each child
  prefix must fit in the corresponding parent prefix, even if no ROA uses
  that address family.
- **CRL, 96 bytes:** `RCL1`, epoch, start, end, count byte, three zeros and
  three serial words, then the signature. The issuer signs its own list.
  List up to three serials in strictly increasing order and pad the rest
  with zeros. Check each certificate against its parent's list and each ROA
  against the final signer's list.
- **ROA, 108 bytes:** `ROA1`, epoch, serial, start, end, origin ASN and
  prefix, then the signature. The final authority signs. Its resource pair
  must cover the prefix. Reject duplicate serials and duplicate ASN/prefix
  payloads, including the maximum length in the comparison.

For the manifest, sort active signed ROA slots by increasing serial before
hashing bytes 0 through 939. Keep the header, path, lists and unused slots
unchanged. This pins the complete set without depending on presentation
order. A single failed check prevents publication of the entire cache.

### Receipt and audit witnesses, 160 bytes

| Offset | Bytes | Field |
| ---: | ---: | --- |
| 0 | 4 | `ROV1` |
| 4 | 1 | Verdict: 0 Valid, 1 Invalid_ASN, 2 Invalid_Length, 3 NotFound |
| 5 | 1 | Winning row, or 0 for NotFound |
| 6 | 2 | First conflicting row pair, or two zeros |
| 8 | 1 | Active row count |
| 9 | 1 | Announcement conflict row, or 0 |
| 10 | 2 | Zeros |
| 12 | 8 | Epoch and verification time |
| 20 | 32 | Pinned manifest digest |
| 52 | 24 | Announcement |
| 76 | 84 | Three rows of 28 bytes: ASN, prefix, serial. Unused rows are zero. |

Rows are numbered from 1 in serial order. A VRP covers a route when its
prefix contains the route, regardless of maximum length. No coverage gives
NotFound. Any covering row with the same ASN and sufficient maximum length
gives Valid. Otherwise, a covering row with the same ASN gives Invalid_Length;
all remaining covered routes give Invalid_ASN. These two reasons refine the
single Invalid state in RFC 6811. Choose the first row in the winning class.

For different ASNs with overlapping prefixes, bytes 6 and 7 select the
lexicographically first pair of row numbers. For either invalid verdict,
byte 9 selects the winning counterexample. Otherwise it selects the first
overlapping row with a different ASN, if any. Overlap works in both directions;
coverage does not. Keep the policy and request with the receipt to reproduce
the decision. A receipt identifies its signed inputs but is not itself signed.

### Denial, 8 bytes

`DEN1` precedes a reason word. The verifier reports the first failure it
encounters. A reason describes this input; it is not evidence that the
remaining objects verified.

| Code | Check |
| ---: | --- |
| 1 | Registry key, time, epoch or resources |
| 2 | Object shape, epoch, serial, reserved bytes or unused slots |
| 3 | Depth, count or remaining path allowance |
| 4 | Certificate or ROA validity interval |
| 5 | Prefix ownership or malformed child resources |
| 6 | Zero or repeated child key |
| 7 | Certificate signature |
| 8 | CRL format, epoch, time, order or signature |
| 9 | Revoked certificate or ROA |
| 10 | ROA origin ASN |
| 11 | ROA prefix encoding or maximum length |
| 12 | ROA signature |
| 13 | Duplicate serial or payload |
| 14 | Manifest digest |
| 15 | Announcement ASN or prefix |
