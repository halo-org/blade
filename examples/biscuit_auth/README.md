# Verify a delegated capability offline

Can tenant 7 read `logs/us/db/blue/entry-1.txt` at a cost of 40? The
issuer grants access under `logs/` with a ceiling of 100. Three delegates
narrow that grant to `logs/us/db/blue/`, read only, with a ceiling of 40.
The last key signs the request. A separate authority confirms the exact
signed request. The verifier returns a signed 256-byte receipt. It never
opens the requested resource.

This is a small Biscuit-inspired protocol, not a Biscuit implementation.
It uses fixed records and explicit checks rather than a rule language.
It has no network access, persistent state or system clock. The caller
supplies a fresh clock and revocations in a trusted policy. **Never take
the policy from the party presenting the token.**

## Authorize one request

Use a POSIX shell and GNU coreutils on Linux. Run these blocks in order
from the repository root after `./bootstrap.sh build`. Descriptor 3 holds
the private policy, including the receipt signing seed. Standard input
holds only public claims, signatures and the request. All example keys
and seeds are public test fixtures. Never use them for real grants.

```sh
d=examples/biscuit_auth
build/blade_rel build --nonfunc --invariants --std "$d/linux.blade" \
  "$d/logic.blade" "$d/service.blade" -o build/biscuit-check
build/blade_rel verify build/biscuit-check
base64 -d >build/biscuit.policy <<'POLICY'
Q0FQMQAAA+gAAAAHCAIAAHsCYl/eAAOeM4U7nzQJmpCed4PB56vcTPk6aPPXYo/ObIUi1L989aAF
gp6GWHP9C26ah+NDOlnYsC1gqUYsWuQkwSsGA9wKNM3OYrhQcZ1iAAAAXwAAAGMAAAAAAAAAAAAA
AAAAAAAAAAAAAAAAAAAdD9oK8euL3oWuJ5Dcdmi4sGlanWV0AMMEqGvBpJ6jTHgMZ9aSV+Bnfziq
t0qwgHBomp/JizXcVhGFW0+PoaBx
POLICY
base64 -d >build/biscuit.token <<'TOKEN'
VE9LMQAEAQBCQ0IxAA8AAAAAAAcAAAAKAAADtgAABDgAAABkAAAAAGxvZ3MvAAAAAAAAAAAAAAAA
AAAAAAAAAAAAAAAAAAAAnbJiIuGZFg9UFEXIhSbLgQV9brM3ksLqTosRmTfivlIWzuEYlFf6fDdo
XAPGEdg5DWFiE/ebWPLfWtsesH16q45qve+yvFQmSS2Mwc4t1G2jTmUs6CaG1BiNl5TO0CnHeuZ4
RDTnwQCBoUq+aFzZ9rkJXdt9PA+nBKzNzQdIDQVCQ0IxAQcAAAAAAAcAAAALAAADtwAABDcAAABQ
AAAAAGxvZ3MvdXMvAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA1mnefWwY6AsIxubYjq1W+bTB24qV
8BcYoEZsDzxDZ63X3aKk1rJ+WzU6RuZUGqY4WP4f7lhTegTCuDonhKFX5NWOKuR3iPp+9UiDOrWg
c84XdWmU3Cdro2bPSs20MQb/c77EqbLT02eLLihpDxex1RxnrUJAiSmn9FLr00KN7wpCQ0IxAgMA
AAAAAAcAAAAMAAADuAAABDYAAAA8AAAAAGxvZ3MvdXMvZGIvAAAAAAAAAAAAAAAAAAAAAAAAAAAA
QkOGmugjNZEzRGSBlXEoMiVTyt3SACAPIQzcGR608Crf8teETbmfnwrpflJIioAr62I8q5+fWoKr
aidWp6wHitFh0oBkhzSAzvMpnNqw8BltHZk6nf1ukkkmo6Sj/1b6eZTRqgDBiAIxRhtsbe3HhRJW
X7cusAHzJMfBBDNqGAxCQ0IxAwEAAAAAAAcAAAANAAADuQAABDUAAAAoAAAAAGxvZ3MvdXMvZGIv
Ymx1ZS8AAAAAAAAAAAAAAAAAAAAA/ztrx0uym8VecwcTuKzzn8UDkGKvvyUmC0D8Pp6qtQt7Nmtz
CMyPulsivOmGleYZGldU5qTa9kZuFVgkvY4H2STfQ/wkwA98LqQ9SCGs6nutyYgdEsf/VTANgAVw
tRjxUUJntZfFKdP2sihde+5iQ/YPeYy5AxkaBUjcdzeUNgNSRVExAQAAAAAAAAcAAAAo28DTGIJF
aYxJjvfuGuceEGxvZ3MvdXMvZGIvYmx1ZS9lbnRyeS0xLnR4dAAAAAAAo6iqSjSFgHKFdlT7COhE
WN8abTzQZw9ui86Bqjy+iqxvWviNn2QcvsFuoKD+7NazuxbPwnbYf3015f88mkp1EWQb0CMfndze
a3Z7636j9Kg9CzvXy/KDoJ0zPMGHVgYBRkFDMQAAAEYAAAPjAAAD/NvA0xiCRWmMSY737hrnHhAU
EjkNcDWzoemNhvV/Ea6S6ztkmYA6e51O8VJ8j18hUBbO4RiUV/p8N2hcA8YR2DkNYWIT95tY8t9a
2x6wfXqr5pvK5BnWJLWACW8xaedGszEoStFM1HcBc1o9IXI3+UwP6ly/xEZ3eaO8726q9xjDtd7Z
LeTUuZkZUbiw5d6pABe6UupCrojYl73+E8pSyK6MrVdnvGHShby05biR7L3g
TOKEN
build/biscuit-check 3<build/biscuit.policy <build/biscuit.token >build/biscuit.ok
test "$(wc -c <build/biscuit.ok)" -eq 256
od -An -tx1 -N8 build/biscuit.ok
```

Expect `41 55 54 31 03 01 01 00`: an `AUT1` receipt for block index 3,
action 1, with a fact. The verifier checks the signatures even if the
policy would allow this action without a fact. The fixture's receipt
verification key in hex is
`ef81b3ad2e3381fb43cb11182b9a03e3e898808515cd41c88021553748e51743`.

## Deny excess cost and compare two grants

The first input replaces the request and fact with a signed request
for 41 and its confirmation. The second supplies an alternative last
block for the same parent. Both last blocks have valid signatures but
the alternative sets the ceiling to 17.

```sh
head -c 776 build/biscuit.token >build/biscuit.excess
base64 -d >>build/biscuit.excess <<'EXCESS'
UkVRMQEAAAAAAAAHAAAAKdvA0xiCRWmMSY737hrnHhBsb2dzL3VzL2RiL2JsdWUvZW50cnktMS50
eHQAAAAAAKOoqko0hYByhXZU+wjoRFjfGm080GcPbovOgao8voqsb6pn89/lfrWE+TeB/y7rCrhe
T9NFRYTNgvnWA3mZitsz/whHc+wU4silUNfAsBPlRFLnQHhdS9x5WmFwDyNQDUZBQzEAAABGAAAD
4wAAA/zbwNMYgkVpjEmO9+4a5x4QtKUImvGKZfzS8yFKmvrOrM8S+Js6GykCHFDbTmVTLD8WzuEY
lFf6fDdoXAPGEdg5DWFiE/ebWPLfWtsesH16q3QGjTfvTvVn9Pz+u803GzhRrKpOspjDQaysAYxV
gYLSJakkLb063ExhRt+rW98j9a0stRT1qKldA0jZE5KN2g6MkygNUjnTdpEJT4T7VPYaXT/JNEM5
GO5aXlt2/G7Ijw==
EXCESS
if build/biscuit-check 3<build/biscuit.policy <build/biscuit.excess >build/biscuit.no; then
  exit 1
else
  test "$?" -eq 1
fi
od -An -tx1 build/biscuit.no
echo 'VE9LMQEEAAA=' | base64 -d >build/biscuit.pair
dd if=build/biscuit.token bs=1 skip=8 count=768 status=none >>build/biscuit.pair
base64 -d >>build/biscuit.pair <<'PEER'
QkNCMQMBAAAAAAAHAAAADQAAA7kAAAQ1AAAAEQAAAABsb2dzL3VzL2RiL2JsdWUvAAAAAAAAAAAA
AAAAAAAAAP87a8dLspvFXnMHE7is85/FA5Bir78lJgtA/D6eqrULezZrcwjMj7pbIrzphpXmGRpX
VOak2vZGbhVYJL2OB9nNW2BZDPd/QtphmxoVzjOjq+fEkFFtex9EQ3aenQ5+kSVscQDlamTucrb0
7kyhK2kEryjOaWKMX9uHy5uggkQE
PEER
head -c 128 /dev/zero >>build/biscuit.pair
echo 'DwVT+zUGQ+kbDILCxJpTSUqpB1Kbi2BUInww4HhzYSs=' | base64 -d >>build/biscuit.pair
if build/biscuit-check 3<build/biscuit.policy <build/biscuit.pair >build/biscuit.fork; then
  exit 1
else
  test "$?" -eq 2
fi
test "$(wc -c <build/biscuit.fork)" -eq 256
od -An -tx1 -N8 build/biscuit.fork
```

Expect `42 41 44 31 00 00 00 17` (denial 23) and then
`4d 49 53 31 03 00 00 00` (a signed `MIS1` witness). **A witness is not
an authorization.** This profile assumes one root per namespace and one
child per parent. Two children are evidence of key misuse only under
that policy. A system that allows branching would interpret them
differently.

## Replay without external I/O

```sh
d=examples/biscuit_auth
build/blade_rel build --nonfunc --invariants --std "$d/replay.blade" \
  "$d/logic.blade" "$d/service.blade" -o build/biscuit-replay
build/blade_rel verify build/biscuit-replay
build/biscuit-replay
```

Replay exits silently with status 0. Its 1,508 schedules cover 166
fixture cases, all 1,320 proper input prefixes, both overlong inputs
and 20 combinations of transfer widths and I/O outcomes. The cases
include zero through three attenuations, preserved limits, wider grants,
revocations at each depth, optional and required facts, and conflicting
siblings in both orders. The replay compares output bytes and exit
status and checks consumption on both input streams.

Separate checks flip each bit in both inputs (10,560 single-bit changes),
reject wrong input lengths without changing the output and exercise all
256 short output capacities. A checksum catches transport corruption. It
is not authentication. Fixtures with recomputed checksums exercise the
signature and authorization checks independently of framing.

## Interface and limits

`logic.blade` is pure. `evaluate(setup, wire, out)` takes exactly 192,
1,128 and 256 bytes. Wrong lengths return zero before writing anything.
Otherwise it returns the output length, or zero if signing fails. Use
only the returned prefix. `service.blade` reads the policy through
`Trust` and the request through `Console`. `linux.blade` binds those effects
to file descriptors. `replay.blade` binds them to separate `MemHost`
streams. Each input must end at EOF. The service accepts partial reads
and writes. A read error or wrong input length produces no record.
A failed write may leave a partial record.

| Exit | Standard output | Meaning |
| --- | --- | --- |
| 0 | 256 bytes starting with `AUT1` | Authorized request |
| 1 | 8 bytes starting with `BAD1` | Denial with a four-byte reason |
| 1 | No complete record | Transport or internal failure |
| 2 | 256 bytes starting with `MIS1` | Conflicting grants |

Check the exit status, exact record length, tag and signature before
relying on a signed result. Pin the receipt verification key separately.
Match the public policy hash, clock and request to the intended operation.
There is no nonce store, quota counter or revocation refresh. Cost is a
per-request limit. A caller that needs single use, aggregate quotas or
rollback protection must enforce them outside this process. Parent key
holders can still issue new grants. Narrowing constrains descendants,
not the authority retained by an earlier signer.

## Encoding

Offsets are decimal from the start of each record. Integers are unsigned
big-endian. Reserved bytes and unused slots must be zero. All digests
are SHA-256. Each Ed25519 signature covers the exact preceding bytes of
its own record, including the four-byte tag. Public keys are 32 bytes,
signatures 64. The verifier compares key encodings. A next key proves
possession only when it signs a child or request.

### Policy on descriptor 3

| Offset | Bytes | Field |
| ---: | ---: | --- |
| 0 | 4 | `CAP1` |
| 4 | 4 | Nonzero clock tick |
| 8 | 4 | Nonzero tenant |
| 12 | 1 | Action mask requiring third-party confirmation |
| 13 | 1 | Revocation count, 0 through 8 |
| 14 | 2 | Reserved |
| 16 | 16 | Nonzero namespace |
| 32 | 32 | Issuer public key |
| 64 | 32 | Third-party public key |
| 96 | 32 | Eight four-byte revocation IDs, active entries first |
| 128 | 32 | Private receipt signing seed |
| 160 | 32 | Digest of bytes 0 through 159 |

Active IDs are nonzero and strictly increasing. The seed and both pinned
keys must be nonzero. The two public keys and the receipt key derived
from the seed must be distinct. The **domain** is the digest of policy
bytes 16 through 95. The **public policy hash** covers bytes 0 through
127, excluding both the seed and the policy checksum.

### Envelope on standard input

`TOK1` is followed by four single bytes: mode (0 for authorization or 1
for fork audit), block count (1 through 4 including the root), fact flag
(0 or 1) and a reserved byte. Four 192-byte slots begin at offset 8.
The count selects a contiguous prefix. At offset 776, authorization has
a 160-byte request and a 160-byte fact slot. The slot is zero when the
flag is clear. Audit requires a clear flag, a 192-byte sibling instead
of the request and 128 zero bytes. A digest of the preceding 1,096 bytes
ends the envelope.

### Grant block

| Offset | Bytes | Field |
| ---: | ---: | --- |
| 0 | 4 | `BCB1` |
| 4 | 1 | Slot index starting at zero |
| 5 | 1 | Nonempty action mask |
| 6 | 1 | Require a fact for every action, 0 or 1 |
| 7 | 1 | Reserved |
| 8 | 4 | Tenant |
| 12 | 4 | Revocation ID |
| 16 | 4 | First valid tick |
| 20 | 4 | First invalid tick |
| 24 | 4 | Positive cost ceiling |
| 28 | 4 | Reserved |
| 32 | 32 | Directory prefix |
| 64 | 32 | Next public key |
| 96 | 32 | Domain for the root, otherwise digest of the signed parent |
| 128 | 64 | Issuer signature for the root, otherwise parent key signature |

Each block must name the pinned tenant. Each new key must be nonzero,
distinct from the three policy keys and fresh along its branch. A child
can extend its parent's directory prefix, remove actions, reduce cost,
move the start later, move expiry earlier or require a fact. It cannot
reverse any of these restrictions. Equality is allowed. All grants and
facts must include the policy tick in their half-open window. Their IDs
must be nonzero, unrevoked and unique along the chain.

Action bits 1, 2, 4 and 8 mean read, write, list and delete. Other bits
are invalid. A path is relative ASCII, padded on the right with zeroes
to 32 bytes. Each component starts with a lowercase letter, digit,
underscore or hyphen. Later characters may also be periods. Components
are nonempty and separated by a slash. A directory must end in a slash
and a request must not. Matching uses the raw bytes up to the first
padding byte. There is no escaping or filesystem normalization.

### Request and fact

A `REQ1` request contains one action bit at offset 4, three reserved
bytes, tenant at 8, positive cost at 12, a nonzero 16-byte nonce at 16,
a path at 32 and the digest of the complete signed last block at 64.
The signature at 96 uses the last block's next key. Dropping a suffix
cannot preserve this proof. The request must match the tenant, prefix,
actions and cost ceiling of the last block.

A `FAC1` fact contains a revocation ID at 4, start at 8, expiry at 12,
the request nonce at 16, the digest of the signed request at 32 and the
domain at 64. The pinned third party signs the first 96 bytes. A fact is
mandatory when required by the final grant or by policy for the requested
action. A supplied fact must always verify.

### Signed results

Both signed results contain the final block index at 4, clock at 8,
tenant at 12 and public policy hash at 32. The receipt key signs the
first 192 bytes. The signature starts at 192.

An `AUT1` receipt contains the action and fact flag at 5 and 6, a reserved
byte, final block ID at 16, cost at 20 and effective start and expiry at
24 and 28. The window intersects the last grant with any supplied fact.
The final next key is at 64. Digests of the signed last block, signed
request and envelope prefix are at 96, 128 and 160.

Audit validates both grants against the same prefix, index and signer.
Both branches must independently pass all grant checks. Siblings may
share an ID. Their 128-byte bodies must differ. Two signatures over the
same body do not qualify. `MIS1` reserves bytes 5 through 7 and 16 through
31. It contains the common signing key at 64, the parent digest or domain
at 96 and the two body digests in bytewise ascending order at 128 and
160. Swapping the siblings leaves the entire witness unchanged. Retain
both signed grants for independent inspection.

### Denials

The verifier checks framing before policy, grants from root to tip and
then either the sibling or the request and optional fact. It returns the
first failure. Denials are unsigned and confer no authority.

| Code | Meaning |
| ---: | --- |
| 1 | Invalid policy or policy checksum |
| 2 | Invalid envelope, padding or checksum |
| 3 | Malformed signed record or path |
| 4 | Zero or reused next key |
| 5 | Bad issuer signature |
| 6 | Bad attenuation signature |
| 7 | Wrong domain or signed parent digest |
| 8 | Wrong block index |
| 9 | Tenant mismatch |
| 10 | Duplicate revocation ID |
| 11 | Revoked ID |
| 12 | Empty or inverted time window |
| 13 | Not yet valid |
| 14 | Expired |
| 15 | Directory outside the parent prefix |
| 16 | Added action |
| 17 | Increased cost ceiling |
| 18 | Extended expiry |
| 19 | Earlier start |
| 20 | Dropped fact requirement |
| 21 | Request outside the permitted directory |
| 22 | Invalid or disallowed action |
| 23 | Zero cost or cost above the ceiling |
| 24 | Invalid terminal signature |
| 25 | Wrong last-block digest |
| 26 | Missing required fact |
| 27 | Bad third-party signature |
| 28 | Fact does not match the nonce, request or domain |
| 29 | Identical sibling bodies |

## What verification covers

The four files declare zero heap and explicit stack and step budgets on
every function. The runner checks the bounds against both code generation
profiles and tests one-unit reductions. The shared budgets cover the
larger requirement, including the in-memory effect handlers. A smaller
profile can have spare stack or steps. The proofs cover the declared
bounds, loop invariants and postconditions, not a theorem of authorization
correctness. The signature primitives, host, clock and policy provisioning
remain trust assumptions. The verifier does not promise constant-time
behavior, secure erasure or key storage.
