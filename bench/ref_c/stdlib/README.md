# Compare stdlib workloads with GCC

Run from the repository root:

    bench/ref_c/stdlib.sh --check
    bench/ref_c/stdlib.sh --pairs 21

The first command checks 112 workloads once without pinning or printing
times. The second also measures performance on CPU 5 using `taskset`. Set
`CPU` to another allowed CPU number if needed. Pinning must succeed.

Both commands need Linux, GCC and the OpenSSL development headers and
library. The OpenSSL provider must support SHA-256, SHA-384, SHA-512,
BLAKE2s, HKDF, ChaCha20, ChaCha20-Poly1305, X25519 and Ed25519.
The optional last argument is a build directory. Both commands bootstrap
the Blade compilers there if missing. The default is `build`.

For checksum checks, `CC` selects the C compiler and `SANITIZE=1` enables
AddressSanitizer and UndefinedBehaviorSanitizer. If Clang cannot link a
sanitized program with its default runtime, the runner tries GCC's
`libasan` and `libubsan` instead. Timed pairs always use unsanitized GCC.

    CC=clang bench/ref_c/stdlib.sh --check
    CC=gcc SANITIZE=1 bench/ref_c/stdlib.sh --check
    CC=clang SANITIZE=1 bench/ref_c/stdlib.sh --check

## What runs

The runner builds the [Blade benchmarks](../../std) and four boundary
suites in this directory with checked Release builds. Dev and Release
both verify each executable. The C driver and kernels compile as C11
at `-O3` without LTO. Separate translation units keep repeated calls
on fixed inputs from collapsing into one operation.

| Blade benchmark | Selected workloads |
| --- | --- |
| parsers | CSV, JSON, S-expressions, buffered lines, RESP, UTF-8, HTTP, plain and masked WebSocket text, CBOR and DNS |
| crypto_encode | LZ77 pack and unpack, CRC32, CRC32C, Adler-32, FNV-1a, hex and Base64 encode and decode |
| crypto | SHA-256, BLAKE2s, ChaCha20, ChaCha20-Poly1305, AEAD streams, random and repeated block compression and decompression |
| protocols | HMAC and HKDF expansion with SHA-256 and SHA-512, PBKDF2 with HMAC-SHA256 |
| http_ws | Request and response writers, client and server frames, masking |
| net_routing | HTTP/2 framing, IPv4 and IPv6 CIDR parsing, longest-prefix lookup |
| mux | Multiplexed transfers, split frames, reactor echo and configuration round trips |
| codecs | CBOR text and items, HTML links, signed tokens, trace records and consensus |
| collections_extra | B+ tree operations and ranges, byte ring singles and blocks, slab pages |
| suite | JSON documents, ring transfers, key and record sorting, map operations, UTF-8 validation, sequence filtering, FIFO and timer operations |
| uri_timer | URI path normalization and percent encoding, timer cancellation and expiry |
| pk_crypto | SHA-512, X25519, Ed25519 signing and verification |
| [access](access.blade) | Bitmap population and vacancy, map tombstones, full B+ tree updates, wrapped ring reads, stale timers, duplicate keys, byte searches, trimming and rate limiting |
| [boundaries](boundaries.blade) | DNS pointers and questions, HTTP chunks, maximum HTTP/2 DATA, WebSocket length changes, IPv6, URI escapes, CSV, RESP, UTF-8 cuts, CBOR widths, nested S-expressions and bytewise frames |
| [blocks](blocks.blade) | Digest padding and prefixes, long HMAC keys, empty salt and partial HKDF blocks, split checksums and overlapping LZ77 copies |
| [messages](messages.blade) | ChaCha20 tails, short AEAD records, empty Ed25519 messages and the first Noise KK flight |

Each implementation checks its own expected checksums. The runner compares
the hexadecimal strings and checks each reported rate against the elapsed
time and workload size. The codecs benchmark reports only elapsed time.
Missing or duplicate selected rows fail. The runner checks the warmup and
every timed pair before publishing any results.

## Read the report

After one warmup the runner alternates Blade first and GCC first. Each
interval includes the checksum fold but not process startup. Each row from
`suite` uses a warmup and the median of five runs inside each sample in
both languages.

The columns ending in `_ns` give median nanoseconds. For byte workloads,
`_Bps` gives bytes per second at those medians. For other workloads,
`_ops_per_sec` gives operations per second. The `speedup` column is the
median of GCC time divided by Blade time within each pair. Values above
one favor Blade.

Count one token operation per issue and verification pair, one trace
operation per record, digest and pop, and one consensus operation per
replicated proposal. Consensus timing includes one election per 32
proposals. The AEAD stream rate counts both sealing and opening. Mux and
reactor rates count 64 bytes per transfer, excluding credit messages and
the return trip respectively.

The four boundary suites count one operation per outer iteration. For
example, one frame operation includes 64 single-byte inputs and two
acknowledgments. A short AEAD operation seals and opens one record. The
Noise operation initializes the initiator, emits its first flight and
closes the state. It does not time a full handshake.

## Scope of comparison

These rows compare work on the same inputs, not equivalent API guarantees.
The C parsers handle the benchmark formats, not arbitrary protocol peers.
The DNS rows read an uncompressed A record, expand a name with two
backward pointers and write an Internet-class question. The HTTP/2 reader
accepts a complete client preface and initial SETTINGS frame, then handles
split DATA and HEADERS frames. CIDR parsing uses the system `inet_pton`
for the address and C code for prefix masking and route lookup.

The [rate limiter](../../../examples/rate_limiter/quota.blade) handles
two tenants at 125 ms intervals. The C reference tracks each tenant's
last four grants in a FIFO. Neither tenant reaches the idle timeout.

The multiplexer implements stream opening, data and credit updates. The
reactor drives a nonblocking Unix socket pair. The configuration parser
handles the benchmark's unescaped strings, booleans and decimal integers.
The consensus workload exercises two replicas in a three-member cluster
with no failed deliveries. The sorting rows use the system `qsort`.

The C references for public keys, protocols, tokens, framed AEAD and the
cryptographic rows in the boundary suites use OpenSSL. The fixed-key
Ed25519 rows and AEAD stream exclude setup. The empty-message row
includes key setup, signing and verification. All keys are public fixtures.
The standalone crypto references assume whole blocks and are not
constant-time. Do not use these benchmarks for secrets.
