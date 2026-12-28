# Compare stdlib workloads with GCC

From the repository root, run:

    bench/ref_c/stdlib.sh --check
    bench/ref_c/stdlib.sh --pairs 21

Both commands need GCC and the OpenSSL development headers and library
(libcrypto with SHA-512, X25519 and Ed25519). They accept an optional
build directory as the last argument and bootstrap the Blade compilers
there if missing. The default is `build`.

The first command checks all 48 workloads once without pinning or printing
times. The second also measures performance on CPU 5 using `taskset`. Set
`CPU` to another allowed CPU number if needed. Pinning must succeed.

## What runs

The runner builds the existing [Blade benchmarks](../../std) with checked
Release builds. Dev and Release both verify each executable. The C driver
and kernels compile separately at `-O3` without LTO so repeated calls on the
same data still produce full outputs.

| Blade benchmark | Selected workloads |
| --- | --- |
| parsers | CSV, JSON, RESP, UTF-8, HTTP, plain and masked WebSocket text, CBOR and DNS |
| crypto_encode | LZ77 pack and unpack, CRC32, CRC32C, Adler-32, FNV-1a, hex and Base64 encode and decode |
| crypto | SHA-256, BLAKE2s, ChaCha20 and ChaCha20-Poly1305 |
| http_ws | Request and response writers, client and server frames, masking |
| net_routing | HTTP/2 framing, IPv4 and IPv6 CIDR parsing, longest-prefix lookup |
| codecs | CBOR text and items, HTML links |
| collections_extra | B+ tree operations and ranges, byte ring singles and blocks, slab pages |
| suite | Ring transfers and timer operations |
| uri_timer | URI path normalization and percent encoding, timer cancellation and expiry |
| pk_crypto | SHA-512, X25519, Ed25519 signing and verification |

Each implementation checks its own expected checksums. The runner compares
the hexadecimal strings and checks each reported rate against the elapsed
time and workload size. The codecs benchmark reports only elapsed time.
Missing or duplicate selected rows fail. The runner checks the warmup and
every timed pair before publishing any results.

## Read the report

After one warmup the runner alternates Blade first and GCC first. Each
interval includes the checksum fold but not process startup. The ring-bytes
and timer-ops rows from suite use a warmup and the median of five runs
inside each sample in both languages.

The columns ending in `_ns` give median nanoseconds. For byte workloads,
`_Bps` gives bytes per second at those medians. For other workloads,
`_ops_per_sec` gives operations per second. The `speedup` column is the
median of GCC time divided by Blade time within each pair. Values above
one favor Blade.

These rows compare work on the same inputs, not equivalent API guarantees.
The C parsers handle the benchmark formats, not arbitrary protocol peers.
For example, DNS reads one uncompressed A record. The HTTP/2 reader
accepts a complete client preface and initial SETTINGS frame, then handles
split DATA and HEADERS frames. CIDR parsing uses the system `inet_pton`
for the address and C code for prefix masking and route lookup.

The public-key rows measure OpenSSL EVP calls from C, not GCC-generated
cryptographic arithmetic. Key setup for fixed Ed25519 inputs and provider
loading are outside the timed intervals. The standalone crypto references
assume whole blocks and are not constant-time. Do not use them for secrets.
