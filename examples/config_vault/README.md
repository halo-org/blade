# Rotate an encrypted configuration secret

The vault rewraps one 16-byte secret for the next epoch. The secret stays
the same. Its encryption key changes. A caller must supply a grant that
authenticates the configuration update and the entire old envelope. The
reply contains the new envelope, never the plaintext.

## Try the Linux adapter

Run `./bootstrap.sh build` from the repository root first. This example
uses a **public test key** and fixed test salts. Do not use them for real
secrets. The adapter reads the trusted setup on file descriptor 3 and one
request on standard input. Both streams must end at EOF.

```sh
vault=examples/config_vault
build/blade_rel build --nonfunc --invariants --std "$vault/linux.blade" \
  "$vault/logic.blade" "$vault/service.blade" -o build/config-vault
build/blade_rel verify build/config-vault
{
  printf %s 0123456789abcdef0123456789abcdef
  printf '\007\004'
  printf %s BBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB
} >build/vault.setup
{
  printf 'CV01\007\005\003\010'
  printf 'epoch=8\nslot=3\n'
  printf '%17s' ''
  printf %s AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA
  printf '\020\000\000\000\001\000\000\000\010\005\123\035\177\073\216\317'
  printf '\136\341\116\104\002\064\074\312\161\003\336\054\056\234\054\335'
  printf '\107\347\047\144\037\177\343\305\072\310\113\022\233\077\051\375'
  printf '\236\065\275\237\331\327\247\332\142\270\131\265\157\277\016\036'
  printf '\041\125\042\342\146\342\135\356'
} >build/vault.request
build/config-vault 3<build/vault.setup <build/vault.request >build/vault.reply
od -An -v -tx1 build/vault.reply
```

The 74-byte reply starts with `08 03` for epoch 8 and slot 3. The next
32 bytes are the new salt (`42` repeated in hex). The remaining 40 bytes
are the sealed frame. Replay checks the entire reply against a test vector
and uses the sealed frame as input for the next rotation.

In the same shell, change the requested epoch without issuing a new grant.
The adapter must return status 1 and produce no output.

```sh
{
  head -c 14 build/vault.request
  printf 9
  tail -c 129 build/vault.request
} >build/vault.changed
if build/config-vault 3<build/vault.setup <build/vault.changed >build/vault.denied; then
  exit 1
else
  test "$?" -eq 1
  test ! -s build/vault.denied
fi
```

## Wire format

Offsets are zero-based. All scalar fields are unsigned bytes. The trusted
66-byte setup contains a 32-byte root key, the current epoch, the highest
revoked grant ID and a fresh 32-byte output salt, in that order.

| Request offset | Bytes | Meaning |
| --- | ---: | --- |
| 0 | 4 | ASCII `CV01` |
| 4 | 1 | Current epoch, equal to the trusted epoch |
| 5 | 1 | Grant ID, strictly above the revocation threshold |
| 6 | 1 | Rights, exactly 3 (open and reseal) |
| 7 | 1 | Input time limit in seconds, 1 through 8 inclusive |
| 8 | 32 | Config text with unsigned `epoch` and `slot` in the root section |
| 40 | 32 | Input salt |
| 72 | 40 | One final AeadStream frame containing the secret |
| 112 | 32 | HMAC-SHA256 over bytes 0 through 111 |

The configuration table holds two entries. A repeated or missing key fails.
Slots range from 1 to 16. The new epoch must equal the current epoch plus
one. Epoch 255 has no successor. The reply consists of the new epoch, the
slot, the output salt and one final frame. To rotate again, use bytes 2
through 73 of the reply at request offset 40 and obtain a new grant.

Both subkeys use HKDF-SHA256 with the root key as input key material and
32 bytes of output. The grant key uses salt `config-vault/grant/v1` and
the current epoch as its one-byte info. Each frame key uses salt
`config-vault/frame/v1` and the frame epoch followed by its slot as info.
AeadStream initializes a separate stream for each frame using that key
and the corresponding 32-byte envelope salt.

## Replay and verification

```sh
vault=examples/config_vault
build/blade_rel build --nonfunc --invariants --std "$vault/replay.blade" \
  "$vault/logic.blade" "$vault/service.blade" -o build/vault-replay
build/blade_rel verify build/vault-replay
build/vault-replay
```

Replay exits silently with status 0. Its 512 schedules pair 16 transfer
sizes with 32 cases, including short writes, bad clocks, revoked grants,
wrong keys and authenticated requests with invalid inner frames. A separate
sequence checks rollback refusal, a full trace ring and two rotations.
A final pair checks slot 16 and grant ID 255, rotates epoch 254 to 255
and refuses a signed request to wrap back to zero.

[Vault](logic.blade) is the compiler-checked pure part. It authenticates
the grant, parses the update, prepares both streams and commits only after
the service reports a complete frame. [VaultService](service.blade) calls
AeadStream to open and seal frames outside the pure closure. The purity
checker cannot establish the disjointness of a ChaCha20 working slice.
The service also runs a public ChaCha20 known-answer check before reading
keys. Only [VaultLinux](linux.blade) binds Console, Clock and KeyStore to
the OS. The application functions declare zero heap. The test runner
checks stack and step limits and rejects one-short budgets. These checks
and the local contracts are not a proof of the protocol or of key erasure.

## Host responsibilities

Use `VaultService.rotate` for an in-memory rotation. The lower-level plan
and commit functions trust the service to authenticate the old frame before
committing. The trace ring records the previous epoch and a decision code,
not the secret, key, grant or configuration. If there is no room for the
success record, the epoch and output remain unchanged. A denial record is
best effort. The Linux adapter keeps its ring only for the current request.

The Linux adapter does not persist state. A supervisor must serialize
requests, supply a fresh salt for every attempt and atomically store the
new epoch and envelope only after a complete successful reply. The vault
rejects the input salt as an output salt but cannot detect reuse across
processes. Supplying an old trusted setup defeats rollback protection.
Treat a short reply or nonzero exit as failure, even if a write exposed a
prefix. The clock bounds elapsed input time, not grant age. It cannot
interrupt a blocked read.
