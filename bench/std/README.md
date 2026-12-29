# Native standard library benchmarks

Run from the repository root on x86-64 Linux:

    bench/std/check.sh

The script builds every module twice, with Dev and Release code generation.
It uses `--nonfunc --invariants` and verifies each executable with both
compilers. It compares each tier's complete output with
[checksums](checksums), including row order and labels.
An optional argument selects the compiler directory. The default is
`build`. The script bootstraps `blade1` and `blade_rel` there if missing.

Each file is a standalone program. Use `--check` to omit timings. Run without
arguments to include timings. Both modes check the workload results.

    build/blade_rel build --nonfunc --invariants --std bench/std/rows.blade -o build/rows
    build/blade1 verify build/rows
    build/rows --check
    build/rows

## End-to-end workloads

- `gateway` routes 8,192 compressed DNS answers by longest IPv4 prefix. It
  sends 4,096 HTTP/1 requests, 2,048 HTTP/2 DATA frames and 2,048 masked
  WebSocket frames. Each path covers payload lengths from 1 to 128 bytes.
- `rows` reads 2,048 quoted CSV rows at varying split points. It checks
  JSON events, packs the text and a UTF-8 label into CBOR, then writes
  and reads a RESP command containing the binary value.
- `jobs` indexes 1,024 batches of 64 slab allocations in a B+ tree. It
  compares timer expiry order with sorted keys, counts early deadlines,
  recycles pages through a byte ring and checks the last seven trace
  records after each batch overwrites the rest.
- `sessions` verifies an Ed25519 signature on the server's X25519 public
  key and runs four Noise KK handshakes. Each session transfers messages
  from 0 to 256 bytes in each direction. The checksum covers signatures,
  handshake flights and encrypted records. The fixed keys and reproducible
  HKDF inputs are **test fixtures only**.
- `capabilities` signs payloads from 0 to 256 bytes, verifies full tokens,
  renews leases and rotates signing keys. It checks the inclusive issue
  time and exclusive expiry time. Rejected tokens must clear all 256
  output bytes, including when just one target field differs.
- `elections` runs three-member Raft scenarios. It checks the term after
  a split vote, quorum commits, duplicate delivery after a lost reply,
  a third replica catching up and replacement of an uncommitted suffix.
- `prefix_routes` checks all 129 IPv6 prefix lengths, host-bit removal,
  longest matches and misses. A full table must still accept replacement
  of a prefix. IPv4 addresses and their IPv6 mappings use separate routes.
- `records` checks chained BLAKE2s tags, X25519 agreement, HKDF direction
  keys and HMAC with PBKDF2-derived keys. It sends 514 authenticated
  records, covering every length from 0 to 256 bytes twice. It then checks
  128 streams with distinct salts. Like `capabilities`, it uses fixed test
  inputs that must not be used as production keys or parameters.
- `render` checks canonical configuration text, recovery from duplicate
  keys and HTML links built from configuration values. It splits a quoted
  S-expression at every byte boundary, checks nested lists against depth
  limits and retries an HTML close with the exact required capacity.
- `streams` writes 20-digit integers in seven-byte chunks, compacts pending
  output and reads lines across short buffers. It checks frame state after
  partial writes and early EOF. The echo workload uses a local socket pair
  and epoll to switch between read and write readiness.

These workloads report elapsed nanoseconds for the whole batch, including
checks and checksum updates. They do not perform external network I/O.
`sha256` reports the median of five 4 MiB runs after one warmup. Its
`--check` mode runs one batch and prints only the hexadecimal checksum.
For comparisons against GCC on individual operations, see the
[C reference suite](../ref_c/stdlib/README.md).

## Checking the reference values

The six programs from `capabilities` through `streams` in the list above
report operations per second. Each operation is one outer loop iteration,
except for Raft replication, which counts log entries. The programs check
intermediate results and compare a final checksum with a fixed value.
To reproduce their checksums, start at 1 and apply
`h = ((h XOR value) * 1099511628211) mod 2^64` in the order shown by
`mix` calls. `absorb` and `digest` mix one byte at a time.

The reference inputs for those checksums come from expected event
sequences, literal output bytes and independent implementations. The
IPv6 cases use Python's `ipaddress` as a reference. The signed tokens
use OpenSSL Ed25519 signatures over the domain and padded binary body.
The record checks use Python's `hashlib` and `hmac`, plus libsodium for
X25519 and ChaCha20-Poly1305. These tools are not required to run the
benchmarks.
