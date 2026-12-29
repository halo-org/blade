# Check an SSH certificate offline

Can the holder of this public key run `publish` as `deploy` from
`192.0.2.43`? This example checks a user or host certificate against a
pinned authority, a signed key revocation list (KRL) and one trusted
request. Only an accepted request gets a signed authorization receipt.
Two conflicting grants for the same serial produce a signed audit
witness instead. **A witness never grants access.**

This is a small binary profile inspired by OpenSSH. It does not read
OpenSSH files, speak SSH, authenticate the presenter or run a command.
The caller supplies the public key it has independently authenticated,
the observed source address and the exact request. All keys in the
walkthrough are public test fixtures, including the receipt signing seed.
Never use them for real decisions.

## Authorize one request

Run these blocks in order from the repository root on Linux after
`./bootstrap.sh build`. The example uses a POSIX shell and GNU coreutils.
Descriptor 3 carries the **private** policy. Standard input carries the
untrusted certificate and KRL. Keep those channels separate.

```sh
d=examples/ssh_cert
build/blade_rel build --nonfunc --invariants --std "$d/linux.blade" \
  "$d/logic.blade" "$d/service.blade" -o build/ssh-check
build/blade_rel verify build/ssh-check
base64 -d >build/ssh.policy <<'POLICY'
U1NIMQEDAgQAAAAAAAAAZAAAAAAAAAAfwAACKwAAAAAAAAAAAAAAAGRlcGxveQAAAAAAAAAAAABw
dWJsaXNoAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAADKRMqZrA7l9ihNwAPfR416p3DT+9cNqaceN
UT27V3vePbwgzFxmYvJfYAXtzxbVwqOiRBUVBWYu25zlOwipju9idWlsZC1qb2ItMDAwMTIzSWtI
erkqVAGsmOlkgvmvcGaQHWAyDpzX0n60upHWfoyHaK/XziaHconrXxnr9gh5pbVsLWDB8yLJZSLq
0KOxgQ==
POLICY
base64 -d >build/ssh.bundle <<'CERT'
U0lHMQEAAABLUkwxBwAAAAAAAAAAAAAfAAAAAAAAAFAAAAAAAAAA+gAAAAAAAABkAAAAAAAAAGYA
AAAAAAAAQAAAAAAAAAAFtz2v5wNURHCWfmgvbQ+cRcC/LBzWv8B5p48qmWw/9c49vCDMXGZi8l9g
Be3PFtXCo6JEFRUFZi7bnOU7CKmO78bjru3V9FYjvczNO6o+3T/TZ9gkkuc4ReKG2Ex4E0gVM+Du
SxqBf5uqmQuPQb78TYT22kp+wQ6+/NbnYUZgSAxDRVIxAQMDCwAAAAAAAABKAAAAAAAAAFoAAAAA
AAAA0jKRMqZrA7l9ihNwAPfR416p3DT+9cNqaceNUT27V3vec3ByaW50LTcAAAAAAAAAAGF1ZGl0
AAAAAAAAAAAAAABkZXBsb3kAAAAAAAAAAAAAb3BzAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
AABwdWJsaXNoAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAQYAwAAAAAAwAACAAAAAAAAAAAAAAAA
AH2i+ogkVZzHl2EAeT5viSCzAeAGbNLIdWe7MqhO37qL5e7CDVHqd8/z/mN4k1jald3hC5POdK8S
OHOx71zNwwMAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAABEB3Cw08hu5vEwc2Ts
wAWx5uypeoAIaoloYRFGuolrbA==
CERT
build/ssh-check 3<build/ssh.policy <build/ssh.bundle >build/ssh.receipt
test "$(wc -c <build/ssh.receipt)" -eq 224
od -An -tx1 -N8 build/ssh.receipt
```

The first eight output bytes are `41 55 54 31 01 03 02 03`. This is an
`AUT1` user receipt for capabilities 0 and 1, role 2, with both critical
options enforced. The request time is 100. Serial 74 is valid from 90
through 209 and falls outside all three revocation sets. The certificate
allows `deploy`, requires `publish` and covers `192.0.2.0/24`.

## Distinguish revocation from conflicting grants

First replace only the signed KRL and framing checksum. The replacement
revokes serials 74 through 80. Then keep the original KRL and add a second
signed certificate with the same serial but a different subject key.
Each invocation below is an independent test, not an update protocol.

```sh
base64 -d >build/ssh.blocked <<'REVOKED'
U0lHMQEAAABLUkwxBwAAAAAAAAAAAAAfAAAAAAAAAFAAAAAAAAAA+gAAAAAAAABKAAAAAAAAAFAA
AAAAAAAAQAAAAAAAAAAFtz2v5wNURHCWfmgvbQ+cRcC/LBzWv8B5p48qmWw/9c49vCDMXGZi8l9g
Be3PFtXCo6JEFRUFZi7bnOU7CKmO7/07cOeLLLuRHGaMxh7+s8zEKMmskg0NL3mzAGNaMTVEId8v
29WQAHOKJRFP/ELtStUR7H8Ludhh7FByPUAECQA=
REVOKED
dd if=build/ssh.bundle bs=1 skip=200 count=528 status=none >>build/ssh.blocked
echo 'Evfk5Pmbxz2UoR9SuWJasQRw+X9CYNC3WY6/1FkqbUs=' | base64 -d >>build/ssh.blocked
if build/ssh-check 3<build/ssh.policy <build/ssh.blocked >build/ssh.denial; then
  exit 1
else
  test "$?" -eq 1
fi
od -An -tx1 build/ssh.denial
echo 'U0lHMQIAAAA=' | base64 -d >build/ssh.pair
dd if=build/ssh.bundle bs=1 skip=8 count=456 status=none >>build/ssh.pair
base64 -d >>build/ssh.pair <<'PEER'
Q0VSMQEDAwsAAAAAAAAASgAAAAAAAABaAAAAAAAAANJ3LkVIvTbg8VrByijB2RBkbrHOdQ+DyPej
PnMY5VkkKXNwcmludC03AAAAAAAAAABhdWRpdAAAAAAAAAAAAAAAZGVwbG95AAAAAAAAAAAAAG9w
cwAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAcHVibGlzaAAAAAAAAAAAAAAAAAAAAAAAAAAA
AAAAAAAEGAMAAAAAAMAAAgAAAAAAAAAAAAAAAACkwxxzrnh4kRSNohcMAYyJcazOgDCoNWibIao4
Gi2axcPzfN9jnKgHf+41+qBNVO+VwtAyggagKZIsn5wWGkIGd767Mh7QCMSCj1stXJqWybzrTy6P
o59POX3gwEQ3AmA=
PEER
if build/ssh-check 3<build/ssh.policy <build/ssh.pair >build/ssh.witness; then
  exit 1
else
  test "$?" -eq 2
fi
test "$(wc -c <build/ssh.witness)" -eq 224
od -An -tx1 -N8 build/ssh.witness
```

The denial is `44 45 4e 31 00 00 00 0b` (`DEN1`, code 11). The next
record starts with `45 51 55 31 01 00 00 00` (`EQU1`, different keys).
Reversing the two certificates leaves every witness byte unchanged.

## Replay without system calls

```sh
d=examples/ssh_cert
build/blade_rel build --nonfunc --invariants --std "$d/replay.blade" \
  "$d/logic.blade" "$d/service.blade" -o build/ssh-replay
build/blade_rel verify build/ssh-replay
build/ssh-replay
```

Replay exits silently with status 0. The memory host runs 1,101 schedules:
81 policy and evidence scenarios, six signature edits with recomputed
framing checksums, 20 short-transfer and fault cases, and 994 truncated
or oversized inputs. It checks input positions and exact output, including
the visible prefix of an interrupted write. The pure core also rejects
8,930 framing errors without touching the output: every proper prefix,
every single-bit edit and one extension per input. A separate sweep checks
all 224 undersized output capacities.

## Trust boundary

[logic.blade](logic.blade) exports `evaluate(setup, wire, out)`. Pass
separate buffers of 232, 760 and 224 bytes. The pure function returns the
number of bytes written. Zero means the sizes, framing magic or checksums
failed. Eight means denial. For a 224-byte record, inspect the tag.

[service.blade](service.blade) reads exactly one policy and one bundle,
requiring EOF on each. It retries short transfers, rejects impossible
counts and stops on a stalled write. [linux.blade](linux.blade) maps
`Trust` to descriptor 3 and `Console` to standard input and output.
[replay.blade](replay.blade) supplies both effects from memory.
All four modules use zero heap.

| Exit | Output | Meaning |
| --- | --- | --- |
| 0 | 224-byte receipt, `AUT1` | One grant matches the trusted request |
| 1 | 8 bytes, `DEN1` | Well-framed input was denied |
| 1 | Empty or incomplete | Framing, I/O or signing failure |
| 2 | 224 bytes, `EQU1` | Conflicting grants, no authorization |

Discard any partial record. A denial is not signed. A consumer must pin
the report verification key independently and check the entire signature,
record tag and expected context before relying on a receipt. The test
verification key is
`e09b84bfd3d71f37b4553971f48a347ac651008b56694e74f0b6e383dd26abe1`.

The caller must maintain an accurate clock and a current KRL generation,
generate a fresh challenge for each authorization and consume it once.
The verifier has no persistent state. It cannot detect a stale policy,
replayed challenges or a conflicting grant that was not supplied. Two
signed KRLs with the same generation are not distinguished by policy.
Use a separate signing key for reports. The process does not erase its
stack. Do not log the policy or let a peer choose its contents. Framing
checksums catch corruption, not malicious replacement.

## Binary profile

Offsets below are decimal, relative to each record. Integers are unsigned
and big-endian. Fixed text fields contain ASCII bytes followed by zero
padding. A full field needs no terminator. Key IDs and principals are
nonempty strings of lowercase letters, digits, dot, underscore or hyphen.
Commands use printable ASCII, including spaces. Comparison is byte for
byte, without shell interpretation, case folding or wildcard expansion.
IPv4 occupies the first four bytes of an address slot with a zero tail.
IPv6 occupies all 16 bytes. Families never match across versions.

### Trusted policy, 232 bytes

| Offset | Size | Field |
| ---: | ---: | --- |
| 0 | 4 | `SSH1` |
| 4 | 4 | Type (1 user, 2 host), requested capabilities, role (1 to 4), address family (4 or 6) |
| 8 | 8 | Current time in seconds |
| 16 | 8 | Exact nonzero KRL generation |
| 24 | 16 | Client source address |
| 40 | 16 | Target principal |
| 56 | 32 | Requested command, or all zeros for none |
| 88 | 32 | Authenticated subject Ed25519 public key |
| 120 | 32 | Pinned CA Ed25519 public key |
| 152 | 16 | Nonzero request challenge |
| 168 | 32 | Private Ed25519 seed for signing reports |
| 200 | 32 | SHA-256 of the first 200 bytes |

The three keys must be distinct. The verifier rejects zero public keys
and a zero seed. Role and capability meanings are application-defined.
A role selects bit `role - 1`. All requested capability bits must be
present. Both masks use only the low four bits.

### Untrusted bundle, 760 bytes

Bytes 0 to 3 are `SIG1`. Byte 4 is the certificate count, 1 or 2.
Bytes 5 to 7 are zero. The KRL starts at 8 and two certificate slots
start at 200 and 464. An unused second slot must be zero. Bytes 728 to
759 hold SHA-256 of the first 728 bytes.

The pinned CA signs the KRL and each certificate separately. Each
signature covers every preceding byte of its record, including the tag,
flags and padding. Time intervals include the start and exclude the end.

### KRL, 192 bytes

| Offset | Size | Field |
| ---: | ---: | --- |
| 0 | 4 | `KRL1` |
| 4 | 4 | Flags byte (range 1, bitmap 2, key hash 4), then three zeros |
| 8 | 8 | Generation |
| 16 | 16 | Validity start and end, eight bytes each |
| 32 | 16 | First and last revoked serial, both inclusive |
| 48 | 16 | Base serial and 64-bit bitmap |
| 64 | 32 | SHA-256 of a revoked subject public key |
| 96 | 32 | CA public key, equal to the pin |
| 128 | 64 | Ed25519 signature |

An absent entry has all-zero fields. An active range begins above zero
and is ordered. An active bitmap is nonempty with base 1 through
`2^64 - 64`. Bit 0 (least significant) selects the base and bit 63 selects
base plus 63. An active key hash is nonzero. The first match in table
order revokes the certificate. No other flags are accepted.

### Certificate, 264 bytes

| Offset | Size | Field |
| ---: | ---: | --- |
| 0 | 4 | `CER1` |
| 4 | 4 | Type, principal count (1 to 4), critical mask, capability mask |
| 8 | 8 | Nonzero serial |
| 16 | 16 | `valid_after` and `valid_before`, eight bytes each |
| 32 | 32 | Nonzero subject public key distinct from the CA |
| 64 | 16 | Key ID |
| 80 | 64 | Four 16-byte principal slots in strictly increasing byte order, unused slots zero |
| 144 | 32 | Forced command |
| 176 | 3 | Source family, CIDR prefix length, nonzero role mask |
| 179 | 5 | Zeros |
| 184 | 16 | Network address with host bits zero |
| 200 | 64 | Ed25519 signature |

Critical bit 0 requires a nonempty forced command and an exact request
match. Bit 1 requires a canonical network and a source in that network.
An absent option's fields must be zero. Unknown critical bits always
deny. In a single-certificate bundle, authorization checks type, subject,
principal, role, source, command and capabilities in that order.

A two-certificate bundle is an audit request only. Both grants must be
well formed, correctly signed, current and unrevoked. The verifier then
checks for the same serial and different subject keys or forced commands.
Absence of a forced command differs from any present command. The audit
does not require either grant to authorize the request. A pair without
that conflict is denied, even if one grant would work alone.

### Signed reports and denials

Both reports carry an Ed25519 signature at offset 160 over the first 160
bytes. Certificate and KRL digests are SHA-256 of the complete signed
records. The public context digest excludes the seed and policy checksum.

| Offset | Size | `AUT1` | `EQU1` |
| ---: | ---: | --- | --- |
| 0 | 4 | `AUT1` | `EQU1` |
| 4 | 4 | Type, requested capabilities, role, critical mask | Reason (1 key, 2 command, 3 both), then three zeros |
| 8 | 24 | Serial, time, generation | Same |
| 32 | 32 | Subject key | CA key |
| 64 | 32 | SHA-256 of policy bytes 0 to 167 | Lower certificate digest |
| 96 | 32 | Certificate digest | Higher certificate digest |
| 128 | 32 | KRL digest | KRL digest |

`DEN1` is followed by a four-byte code. The verifier checks the policy,
bundle shape, KRL and certificates in wire order before applying the
single-grant or pair rules. Each signature is checked before interpreting
its signed fields.

| Code | Cause |
| ---: | --- |
| 1 | Invalid trusted policy |
| 2 | Invalid count, reserved bytes or unused certificate slot |
| 3 | Malformed KRL or wrong issuer field |
| 4 | KRL signature |
| 5 | KRL generation mismatch |
| 6 | KRL outside its validity interval |
| 7 | Malformed certificate, including principal order or padding |
| 8 | Certificate signature |
| 9 | Certificate outside its validity interval |
| 10 | Unknown or malformed critical option |
| 11 | Serial range revocation |
| 12 | Serial bitmap revocation |
| 13 | Subject key hash revocation |
| 14 | Pair without a qualifying conflict |
| 15 | Wrong certificate type |
| 16 | Principal absent |
| 17 | Source outside the allowed CIDR or wrong family |
| 18 | Forced command mismatch |
| 19 | Capability not granted |
| 20 | Subject key mismatch |
| 21 | Role not granted |
