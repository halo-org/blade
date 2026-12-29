# Native standard library benchmarks

Run from the repository root on x86-64 Linux:

    bench/std/check.sh

The script builds every module twice, with Dev and Release code generation.
Both compilers verify each executable. The script compares each tier's
complete output with [checksums](checksums), including row order and labels.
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

These workloads report elapsed nanoseconds for the whole batch, including
checks and checksum updates. They do not perform external network I/O.
`sha256` reports the median of five 4 MiB runs after one warmup. Its
`--check` mode runs one batch and prints only the hexadecimal checksum.
For comparisons against GCC on individual operations, see the
[C reference suite](../ref_c/stdlib/README.md).
