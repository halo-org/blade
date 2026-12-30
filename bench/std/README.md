# Native standard library benchmarks

Run from the repository root on x86-64 Linux:

    bench/std/check.sh

The script checks formatting and builds every module with Dev and Release
code generation. It uses `--nonfunc --invariants` and verifies each executable
with both compilers. The two `audit --status --nonfunc` reports must match.
Every top-level function declared in a benchmark must have proved stack,
zero heap and step bounds. This check excludes imports and generated generic
instances.

The script compares Dev and Release output for each module and names the
module if they differ. It compares each tier's complete output with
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

## Combined workflows

Each `workflow_` program has eight workloads with zero heap bounds.
All keys, seeds, ephemeral inputs and nonce sequences are public
**test fixtures only**. Do not use them in real sessions.

- `workflow_archive` compresses LZ77 blocks and signs a CBOR manifest with
  Ed25519. The manifest records the original length, the CRC32 of the
  compressed block and the Adler32 and SHA-512 of the original bytes.
  The reader retries all 66 incomplete prefixes of the encoded digest.
  The restore path verifies the signature, checks the fields and compares
  the decompressed bytes with the input.
- `workflow_codecs` checks truncated UTF-8, malformed inputs and recovery
  after a reader reset. It reloads canonical configuration text, validates
  a UTF-8 value and writes a quoted JSON string. Both JSON and S-expression
  readers accept that string. It then passes through CSV and RESP without
  losing the quotes or comma.
- `workflow_consensus` rotates the Raft leader across three replicas. The
  term and leader ID in each committed entry select a capability lease.
  The benchmark checks expiry, escapes the verified label as HTML and
  frames it with a buffered writer. A local socket pair exercises partial
  reactor reads and writes. A buffered reader checks the reply.
- `workflow_journal` pairs slab page numbers in a FIFO with bytes in a
  byte ring. It replays 64 trace records into a B+ tree and checks the
  last write to each of 32 keys. The drain path compares timer expiry
  with sorted deadlines and removes each expired key.
- `workflow_mux` normalizes URI paths and assigns streams by IPv4 prefix.
  It splits a length-prefixed frame, a Mux message and an HTTP/2 DATA
  frame at different boundaries. The relay keeps both Mux streams open
  but starts fresh HTTP/2 state for each transfer. Other cases check
  credit exhaustion, reset, half-close and early EOF.
- `workflow_transport` combines X25519 agreement, HKDF, BLAKE2s and HMAC.
  It checks byte carries in ChaCha20-Poly1305 nonces and sequence fields
  in authenticated stream headers. To rotate Noise KK keys it closes the
  old session and performs a fresh handshake. The duplex case interleaves
  two independent sessions in both directions.

These programs use the checksum formula above. The reference rows record
matching Dev and Release results after checks on bytes, state transitions
and round trips. They are regression checks, not independent cryptographic
vectors. Timings include those checks.

Throughput usually counts outer loop iterations. A journal case is one
batch. `archive-recover` counts a complete truncation sweep as one case.
`lease-handover` and `lease-heartbeat` count log entries.
`channel-transcript` counts tags, `channel-carries` counts packets and
`channel-duplex` counts messages across both sessions and directions.

## Stateful pipelines

The six `workload_` programs have eight workloads each. Like the combined
workflows, they include checks in the timings. All seeds, keys, salts,
nonces and signed data are **public test fixtures only**.

- `workload_allocator` runs a queue of 64 live pages. Generated actions
  rotate the queue, recycle pages and change priorities. A byte ring
  carries priorities alongside the FIFO of page versions. The benchmark
  compares a B+ tree range scan with sorted tickets, a sequence search
  for the first pending ticket and a bitmap of eligible pages.
- `workload_formats` loads two configuration records, one with embedded
  quotes and a comma. It reads split CSV fields, writes a JSON array
  and checks the corresponding S-expression. A CBOR array carries the
  list and a four-byte UTF-8 scalar inside a RESP bulk value. The reader
  rebuilds both binary envelopes and compares them byte for byte. Cases
  include malformed inputs, reader resets and short output buffers.
- `workload_gateway` maps DNS A and AAAA answers to four Mux streams by
  longest CIDR match. It normalizes URI paths and forwards fixed and
  chunked HTTP/1 bodies through HTTP/2 DATA frames. A WebSocket ping
  separates two fragments of each Mux message. After all streams run
  out of credit, the relay grants one byte to each in reverse order.
- `workload_log` builds SHA-256 trees for every prefix of 16 entries.
  It carries an unpaired node up a level and checks every inclusion path.
  The reader verifies Ed25519 signatures on CBOR tree heads. Duplicate
  and older heads must leave the accepted size and root unchanged. This
  tests increasing sizes, not consistency proofs between trees.
- `workload_sealed` compresses four LZ77 blocks per archive. HKDF separates
  the keys for the header, HMAC and authenticated stream. The receiver
  reads ChaCha20-Poly1305 records through a 37-byte ring. It verifies the
  manifest HMAC, checks the CRC32 of each compressed block and compares
  the restored bytes, Adler32 and SHA-512 with the original input.
- `workload_tenants` commits two rounds of quotas to a three-replica Raft
  log. Each committed index fences a capability lease. A B+ tree holds
  each tenant's remaining quota. After early renewal the previous lease
  cannot spend that quota and its timer cannot evict the new lease. The
  benchmark checks all 48 decisions in the trace journal.

Throughput counts batches for `pool-*` and requests for `edge-*`. The
format cases count records or Unicode scalars. Log cases count leaves,
tree heads or individual paths. The three stream cases in `workload_sealed`
count archives. The other cases count blocks, key expansions, headers or
ring transfers. Tenant cases count grants, except `tenant-table`,
`tenant-quotas` and `tenant-overlap`, which count complete batches.

The checksums use the `mix` formula above. Independent Python models of
these pipelines reproduced all 48 rows. The reference calculations used
`hashlib`, `hmac` and `zlib` for hashes and checksums, and libsodium for
Ed25519 and ChaCha20-Poly1305. The log benchmark also checks the final
root and signature against literal reference bytes. The benchmarks do
not need these tools at run time.

## Boundary workloads

Each `workset_` program checks eight workloads. Timings include assertions
and the `mix` checksum described above. Each throughput figure counts the
cases described below.

- `workset_buffers` reads prefixes of 128 bytes with and without a
  delimiter. It compares peeking with consuming bytes and checks the
  stop reason for each read. The write cases forward the same prefixes
  in chunks of 1, 7 or 16 bytes. Each prefix counts as one case.
- `workset_frames` tests every header byte and varies where a frame
  splits across input buffers. Cases count headers or frames, including
  resets, timeouts, partial writes, early EOF and overlong write counts.
- `workset_maps` runs batches of 64 map inserts with distinct or colliding
  starting slots. It checks replacement at capacity and reuse of deleted
  slots. The bitmap cases count removals and check the first free bit and
  population after each removal.
- `workset_numbers` counts integer conversions or input strings. It checks
  signed and unsigned limits, all prefixes of two decimal limits and
  decimal and hexadecimal output with exact and one-byte-short buffers.
- `workset_paths` checks path lengths, embedded NULs, prefix copies,
  argument copies and formatted log lines without making file system
  calls. The units are paths, copies or attempted log lines.
- `workset_queues` runs generated actions on a 64-slot FIFO. It checks
  overflow, underflow, rotations of up to a full turn and delivery in
  sorted order. Cases count actions, rotations or delivered tickets.
- `workset_radix` counts input lengths, damaged positions or candidate
  symbols. Hex and Base64 round trips cover lengths 0 to 1,024. Failed
  decodes must clear the output. The Base64 cases include noncanonical
  padding bits.
- `workset_sequences` sorts every prefix of 256 keys in both integer
  widths. Each case checks the untouched suffix and the order of both
  results. The rank cases also check the first occurrence of each of 64
  search keys or the end position on a miss.
- `workset_unicode` compares scalar decoding with whole-string validation.
  Cases count byte combinations, decoded scalars or prefixes and suffixes
  of a string with characters of all four UTF-8 widths.
- `workset_uris` checks percent escapes with exact and short buffers,
  normalization of encoded dot segments and parsing of query fields.
  Cases count byte strings, candidate escapes, paths or URI references.

Independent Python calculations reproduced the reference rows using
integer conversions, byte strings, dictionaries, sets, `base64`,
`bisect`, the UTF-8 codec, `urllib.parse` and expected frame transitions.
The queue reference uses SplitMix64 samples and a `collections.deque`.
The benchmarks do not need Python at run time.

## Stateful operations

Each `workstream_` program reports eight checksums. Timings include the
checks and the `mix` updates. The operation counts use these units:

- `workstream_bytes` counts byte keys, pattern positions, padded strings
  and overlapping copies. It checks both search directions, repeated
  prefixes, whitespace trimming and moves in both directions.
- `workstream_checksums` compares incremental CRC32, CRC32C, Adler32 and
  FNV-1a with one-shot results. Each message includes an empty update
  between two pieces.
- `workstream_consensus` counts complete Raft scenarios. A new leader
  replaces an isolated leader's uncommitted log. Split elections check
  that a restart preserves the vote before the next term resolves the tie.
- `workstream_generators` counts signed samples, byte packets, pairs of
  integer widths and individual actions. It checks range limits, a guard
  byte and agreement between generators with the same seed.
- `workstream_h2` counts HTTP/2 frames. Cases split PING at every byte,
  increase connection and stream windows across the maximum, retry DATA
  with restored credit and check exact and short output buffers.
- `workstream_hash` counts messages. It compares contiguous and prefixed
  SHA-256 and SHA-512 inputs, checks output boundaries for SHA-384 and
  verifies full and truncated HMAC-SHA256 tags. Keys are test data only.
- `workstream_reactor` counts local socket echoes, epoll token changes
  and half-closes. Echoes vary both read and write limits. The receiver
  distinguishes an idle nonblocking socket from EOF in a partial frame.
- `workstream_slabs` counts half-slab refills, single-page recycling
  attempts, transfers between two slabs and allocation bursts.
- `workstream_timers` counts batches of 64 deadlines or single clock
  updates. It checks tie order, cancellation with stale handles and
  saturation at the last representable tick.
- `workstream_trace` counts attempted records or complete frames. It
  checks rejection and eviction, sequence exhaustion, the digest of
  queued bytes and every incomplete prefix of a frame.
- `workstream_uring` counts batches. It models partial writes and
  reverse-order read assembly, then replays eight 16-byte io_uring
  completion records per batch through a 131-byte `ByteRing`. It measures
  user-space processing, not kernel latency. Importing `IoUring` requires
  accounting for dynamic mappings, so this zero-heap workload uses local
  jobs and completion records instead of invoking `uring-run`.

Independent Python calculations reproduce the 88 rows using `hashlib`,
`hmac`, `zlib`, integer checksum and SplitMix64 calculations, byte slices,
sets, ordered deadlines and a queue of serialized trace events. Protocol
references use packed frame headers and expected state transitions. The
benchmarks do not require Python at run time.

## Wire formats and collections

Each `workunit_` program checks its results in both timed and `--check`
mode. The operation counts include the following work:

- `workunit_btrees` counts range scans, reshape cycles and sparse lookups.
  A cycle removes 96 of 128 entries, scans the remaining keys, reinserts
  the removed keys in reverse order and scans the full tree again.
- `workunit_cbor` counts items. It splits an encoded integer or byte
  string just before the last byte and resumes the reader. Nested arrays
  and maps check the 32-level depth limit and duplicate-key rejection.
- `workunit_csv` counts fields. It resumes a reader at every output
  capacity below 256 bytes and writes quoted fields with exact or short
  buffers. The symbol cases try every byte between two letters.
- `workunit_dns` counts pointer chains and questions. Each chain reads
  the root and 17 successive compressed names. Questions exercise both
  ends of the legal pointer range and all six incomplete prefixes.
- `workunit_html` counts title attributes, two-part text writes and
  nested documents. Resetting the output buffer between writes must
  preserve the stack of open tags.
- `workunit_keys` counts Ed25519 signing and verification round trips
  and two-party X25519 exchanges. All key material is deterministic
  test data, not suitable for use outside the benchmark.
- `workunit_lists` counts S-expressions converted to JSON arrays. The
  writer retries after a zero-capacity output window. A separate JSON
  reader checks each array and each numeric or string token.
- `workunit_lz` counts LZ77 blocks. It compresses every prefix through
  512 bytes and a full 8,448-byte block. Constructed matches test all
  lengths from 4 to 131 bytes, including overlapping copies.
- `workunit_resp` counts RESP3 integers, maps and nested aggregates. It
  checks split decimal input, length-prefixed binary values in maps,
  and the depth limit on arrays and sets.
- `workunit_websocket` counts mask operations, two-fragment binary
  messages and control frames. The message cases compare partial writes
  from clients and servers, including empty first or last fragments.

Independent Python calculations reproduce all 84 checksums using sorted
maps, byte strings, `csv`, `html`, `json`, wire-format encoders and a
reference LZ77 encoder. The key cases use libsodium through Python's
`ctypes`. Running these programs does not require Python or libsodium.

## Input and buffer boundaries

Each `workvector_` program times eight workloads, including the checks
and checksum updates. All keys, salts, nonces and password inputs are
**public test fixtures only**. The operation counts use these units:

- `workvector_aead` counts ChaCha20-Poly1305 records. A batch contains
  513 records in one stream. The single-record cases initialize and
  finish a separate stream for each record. Both modes check the final
  flag, compare the recovered bytes and hash the entire wire image.
- `workvector_blake` counts BLAKE2s digests of prefixes from 0 to 512
  bytes. The chain cases replace the first 32 input bytes with the
  previous digest before extending the prefix.
- `workvector_config` counts tables of 1 to 64 entries. It tests duplicate
  keys and short entry and text buffers. After each attempt it parses
  the complete table and retries a short write with an exact fit.
- `workvector_http` counts pairs of pipelined requests or individual
  responses. Each pair splits 256 bytes between a fixed-length body
  and a chunked body. The reader checks both message boundaries with
  input windows of 1 or 73 bytes.
- `workvector_kdf` counts derived outputs. PBKDF2-HMAC-SHA256 varies
  password length across the hash block boundary. HKDF-SHA512 compares
  separate extract and expand calls with the combined operation.
- `workvector_mux` counts data frames. Up to eight streams exhaust their
  credit, receive grants in reverse order and retry short sends. After
  one side closes, the other sends a final 64-byte reply.
- `workvector_network` counts address lookups. It varies the first bit
  that differs from an IPv4 or IPv6 address, checks the longest match
  and parses the selected prefix back from its canonical CIDR text.
- `workvector_radix` counts messages. Hex and Base64 encoders process
  packets of 1, 5, 31 or 127 bytes. Base64 carries incomplete triples
  into the next packet. Both outputs must match a single encoding pass.
- `workvector_uris` counts paths up to 64 segments deep. It compares
  literal and percent-encoded dot segments and checks that normalizing
  an already normalized path leaves the bytes unchanged.
- `workvector_utf8` counts Unicode scalar values, excluding surrogates.
  The prefix cases also try every incomplete encoding of each scalar
  and require the decoder to consume no bytes.

Independent Python calculations reproduce the 80 checksums. They use
`hashlib`, `hmac` and libsodium for the cryptographic operations, byte
strings for the wire formats, `ipaddress` for route selection and the
standard Python codecs and path functions for text. Neither Python nor
libsodium is required to run the benchmarks.

## End-to-end wire formats

Each `workwire_` module runs eight cases. Times include validation and
the checksum fold. All keys, nonces and message contents are **public
test fixtures only**.

- `workwire_archive` counts LZ77 blocks. It expands a literal followed
  by a match, encodes the result as a CBOR byte string, validates the
  encoding and hashes the whole CBOR item with SHA-512.
- `workwire_bulk` counts single-field CSV rows inside RESP bulk values.
  The receiver checks the outer length and recovers every prefix of a
  field containing quotes, commas, carriage returns or line feeds.
- `workwire_chain` counts signed capability tokens. Each batch starts
  with a zero digest. The next payload carries the SHA-256 digest of
  the previous token's Base64 text. The verifier accepts a token just
  before expiry and checks that rejection at expiry clears the output.
- `workwire_courier` counts WebSocket text frames carrying Base64 data.
  Both client and server cases split the final byte from the rest of
  the frame and decode the recovered text back to the original bytes.
- `workwire_envelopes` counts ChaCha20-Poly1305 records. A four-byte
  header identifies the domain, sequence number and message length.
  The benchmark uses it as the HKDF salt and as authenticated data.
  It checks both a successful open and a changed-domain rejection.
- `workwire_journal` counts attempts to record trace events. Every third
  attempt drains one event. The receiver chains the retained payloads
  with keyed BLAKE2s and includes sequence numbers and event kinds in
  the checksum. The ring either rejects or evicts on overflow.
- `workwire_leases` counts batches of 64 slab pages. The first 32 timer
  expirations immediately recycle their pages. Each expiration must
  agree with a B-tree ordered by deadline and insertion number.
- `workwire_links` counts Mux messages sent in split HTTP/2 DATA frames
  across one, two, four or eight streams. After receiving a message the
  peer restores the sender's credit with a window update.
- `workwire_markup` counts S-expressions. List boundaries open and close
  HTML elements. Atoms include characters that need escaping. The writer
  resets its output buffer after each token without losing nesting state.
- `workwire_routes` counts DNS A records. The reader expands a compressed
  owner name and selects a URI path by longest IPv4 prefix match. The
  checksum includes the prefix length, printed IP and normalized path.

Independent Python references reproduce the 80 checksums using byte
strings, priority queues, standard codecs and hash functions. The
Ed25519 and ChaCha20-Poly1305 reference operations use libsodium.
The benchmarks need neither Python nor libsodium at runtime.

## Record writers

Each `writer_` module runs eight cases. Times include reading back or
checking the results. The keys, nonces, salts and small iteration counts
are **public test fixtures only**.

- `writer_accounts` counts tagged records. It derives a BLAKE2s key for
  each record with three iterations of PBKDF2-HMAC-SHA256. Input secrets
  include lengths just below, at and above the HMAC block size.
- `writer_batches` counts batches of 64 queued requests. A B-tree orders
  requests by priority. After the first 32 releases reuse their slab
  pages for new requests, the writer cancels the original requests in
  FIFO order and drains the replacements by priority.
- `writer_catalog` counts quoted CSV rows. It reads back a decimal ID
  and a field that can contain quotes, commas or line breaks. It writes
  the pair as a JSON number and string in an array.
- `writer_channel` counts ChaCha20-Poly1305 records. Both peers compute
  the same X25519 shared secret. After the first record, HKDF uses the
  previous tag as its salt to derive the next key and nonce.
- `writer_commits` counts committed Raft entries. A follower logs each
  term and value in a trace ring. The reader drains pairs of events and
  any final odd event, folding sequence numbers and payload CRCs into
  the checksum.
- `writer_events` counts CBOR arrays inside RESP bulk strings. It checks
  both the event ID and the payload across changes in the byte widths
  of CBOR integers and lengths.
- `writer_fragments` counts write and read pairs on a byte ring. Short
  transfers feed rolling CRC-32 and Adler-32 checksums. A final drain
  must bring the reader's CRC-32 into agreement with the writer's.
- `writer_frames` counts masked WebSocket frames carried in HTTP/2 DATA
  frames on one to eight streams. The receiver splits both layers and
  checks payloads of 125 and 126 bytes on either side of the WebSocket
  length encoding change.
- `writer_hosts` counts DNS AAAA records with compressed owner names.
  The reader selects the longest IPv6 prefix and percent-encodes the
  printed address for a URI query. Decoding must recover the text.
- `writer_receipts` counts signed roots of two-leaf SHA-512 trees. The
  leaves and parent use distinct one-byte prefixes. The reader decodes
  the Base64 signature and verifies it with Ed25519.

Independent Python references reproduce all 80 checksums using standard
codecs, byte strings, dictionaries and hash functions. They use libsodium
for X25519, ChaCha20, ChaCha20-Poly1305 and Ed25519. Neither Python nor
libsodium is needed to run these benchmarks.

## Transfer workloads

Each `xfer_` module runs eight cases. Rates include the checks performed
by the receiver. Keys, salts, nonces and iteration counts are **public
test fixtures only**.

- `xfer_approvals` counts documents. The author signs a BLAKE2s digest
  and the reviewer signs the digest together with the author's signature.
  Each document requires two Ed25519 verifications.
- `xfer_armor` counts records. The sender derives a root key once with
  PBKDF2-HMAC-SHA256 and uses HKDF for each record's key and nonce.
  The receiver decodes the Base64 ciphertext and tag, opens the
  ChaCha20-Poly1305 record and compares the plaintext with the input.
- `xfer_bindings` counts messages in both directions. The peers agree on
  an X25519 shared secret and derive two directional keys with HKDF.
  A hex-encoded 128-bit HMAC-SHA256 tag must verify only in the intended
  direction.
- `xfer_chunks` counts HTTP/1.1 responses carrying Base64 data as a JSON
  string. The sender alternates between Content-Length and chunked
  framing across decimal and hexadecimal length boundaries.
- `xfer_frames` counts masked WebSocket frames stored in RESP bulk
  strings. The receiver splits each frame into two reads and checks the
  unmasked binary payload.
- `xfer_markup` counts CSV rows. The reader renders each decoded field as
  both a title attribute and text in a single HTML element. Quotes in
  the field require different escaping in all three contexts.
- `xfer_packets` counts HTTP/2 DATA frames on eight streams. Each frame
  carries a tagged LZ77 block with one literal run and one back-reference.
  The receiver restores the repeated pattern and computes its CRC-32.
- `xfer_rank` counts batches of 128 keys. A B-tree alternates minimum
  and maximum removals. Binary search in a sorted copy checks the rank
  of each removed key.
- `xfer_slots` counts batches of 64 timers. A FIFO supplies 32 handles
  for cancellation and replacement. Stale handles must not cancel the
  replacements, even when all deadlines coincide.
- `xfer_traces` counts events. A trace ring and a byte ring receive the
  same payloads in pairs. The reader reconstructs each payload in two
  reads and updates a running CRC-32.

Independent Python references reproduce all 80 checksums. They use
libsodium for Ed25519, X25519, ChaCha20 and ChaCha20-Poly1305. The
benchmarks do not need Python or libsodium at runtime.

## Log pipelines

Each `xlog_` module runs eight cases. Rates include the receiver's checks.
The keys, salts, nonces and low iteration counts are **public test
fixtures only**.

- `xlog_events` counts trace events. The reader drains groups of three,
  puts each payload in a RESP bulk string and sends it on the actor's
  HTTP/2 stream. Two reads must recover the original payload.
- `xlog_expiry` counts batches of 64 timers. A B-tree maps timer tags
  to slab pages. The benchmark cancels 32 timers before reusing their
  pages. Deadlines that saturate the clock must expire in insertion
  order.
- `xlog_grants` counts signed capability tokens. Each token after the
  first includes the SHA-512 digest of the previous token's Base64 text.
  After Ed25519 verification, a B-tree records the new serial number
  and drops the previous one.
- `xlog_ledger` counts encrypted records. PBKDF2 derives a stream master
  key and a separate BLAKE2s key. Each record after the first carries
  the keyed digest of its predecessor. Both ends must finish the
  ChaCha20-Poly1305 stream after the final record.
- `xlog_links` counts CSV rows. Two reads recover a quoted field. The
  writer uses the field as HTML link text and percent-encodes it as a
  query parameter in the link target.
- `xlog_manifests` counts configuration files. Each file stores an LZ77
  block as a Base64 query parameter in a relative URI. The reader checks
  the canonical configuration, decodes the URI, restores the block and
  hashes the original bytes with SHA-384.
- `xlog_relay` counts Mux messages on one to eight streams. A blocked
  write triggers a credit update before retry. Masked WebSocket frames
  carry the messages to a receiver that splits each Mux input in two.
- `xlog_replay` counts batches of 32 queued writes. Two Raft replicas
  exchange leader and follower roles partway through the batch. The new
  follower replays the committed log into a B-tree and reads the latest
  value for each key in order.
- `xlog_routes` counts DNS A records with compressed owner names. A CIDR
  check and the record's lifetime select a live or archive URI. The
  writer normalizes the path and posts the address over HTTP/1.1.
- `xlog_sessions` counts request and receipt pairs. A Noise KK handshake
  establishes a fresh session every 16 requests. The receiver returns
  the SHA-256 digest of each request over the reverse encrypted channel.
- `xlog_trees` counts S-expressions nested up to 32 levels deep. One
  traversal writes both definite-length CBOR arrays and JSON arrays.
  The checksum includes both encodings.

Independent Python references reproduce all 88 checksums. They use
libsodium for X25519, Ed25519, ChaCha20 and ChaCha20-Poly1305. Running
the benchmarks requires neither Python nor libsodium.

## Record pipelines

Each module runs eight cases. The operation count includes complete
batches where the benchmark processes several records at once.

- `xpipe_batches` counts batches of 96 jobs. A ring holds the pending
  jobs in arrival order. A B-tree tracks the smallest key and maps jobs
  to slab pages. A reverse map must agree before the worker can release
  a page for the next job.
- `xpipe_cache` counts batches of 24 expirations. A 191-byte trace ring
  keeps only the newest events. The reader checks sequence numbers and
  folds a CRC-32 of each surviving payload into the checksum.
- `xpipe_frames` counts HTTP/1.1 requests sent as HTTP/2 DATA. The sender
  alternates between a content length and chunked encoding. The receiver
  joins two frame fragments, applies flow control and checks the request.
- `xpipe_labels` counts DNS questions. The reader expands a shared suffix
  before the writer pairs the question with its sequence number in a CBOR
  array and hashes the array with SHA-256.
- `xpipe_letters` counts CSV rows. Each field contains an HTML span whose
  text is a JSON string. Reading the field must recover the exact markup,
  including escaped entities and embedded quotes.
- `xpipe_notes` counts encrypted notes. HKDF-SHA256 derives the key and
  nonce from a header and a public test secret. Base64 transports the
  ChaCha20-Poly1305 ciphertext and tag. Opening the envelope must restore
  the original note.
- `xpipe_notices` counts RESP bulk strings. A server sends each string
  in a binary WebSocket frame through a byte ring. The receiver joins
  two reads and checks the payload. Frames include both sides of the
  126-byte length transition.
- `xpipe_receipts` counts hex receipts. PBKDF2-HMAC-SHA256 takes the
  SHA-512 digest of a record as its salt. The first derived key tags the
  record with BLAKE2s. The second tags that result. Both tags must survive
  a hex round trip.
- `xpipe_routes` counts IPv6 lookups. The longest matching prefix chooses
  a Mux stream. The receiver extracts the percent-encoded IP address from
  a URI query and compares it with the original text.
- `xpipe_windows` counts batches of 96 observations. Every eight samples,
  the reader sorts a copy of the current window and reports its size,
  minimum, lower median and maximum in a CBOR array with an Adler-32
  checksum.

The keys, nonces and low iteration counts are public test fixtures only.
Independent Python references reproduce all 80 checksums. They use
libsodium for ChaCha20 and ChaCha20-Poly1305. Neither Python nor
libsodium is required to run the benchmarks.

## Staged data conversions

Each module times eight cases. The operation count measures complete
conversions, including the checks on the result.

- `xstage_attest` signs a SHA-384 document digest with Ed25519. The
  receiver decodes the Base64 envelope and verifies the signature on
  the received digest. The keys are public test fixtures.
- `xstage_buckets` counts batches of 128 observations. Each update writes
  the new count to a hash map and a B-tree. A range scan returns up to
  nine consecutive bins and checks their counts against the map.
- `xstage_commands` percent-encodes a binary command and quotes it as an
  S-expression string. The reader joins two input fragments and decodes
  the command. The checksum covers the wire CRC-32, the split position
  and the recovered bytes.
- `xstage_delegates` writes a DNS SRV record and reads back the target
  host and port. It constructs an HTTPS URL and checks that the URI
  parser recovers both fields.
- `xstage_exports` reads UTF-8 text that mixes scalar values of all four
  encoded widths. Each export is a JSON array of decimal code points.
- `xstage_followers` counts leadership changes. A third replica votes
  for the new leader, who replaces an uncommitted entry and sends
  the updated log to the former leader, which writes the committed terms
  and values as CBOR and computes a CRC-32.
- `xstage_gaps` counts batches of 64 timers. The scheduler cancels and
  requeues some timers, checks that their old handles no longer work
  and sends expirations to a ring in deadline order.
- `xstage_handshakes` signs two X25519 public keys and a variable-length
  context with Ed25519. Both peers compute the shared secret. The
  benchmark checks agreement and uses the result to key a BLAKE2s digest
  of the signature. This is a test fixture, not a protocol for deployment.
- `xstage_messages` counts captured WebSocket frames. A client compresses
  the message with LZ77, masks the frame and percent-encodes it for
  replay. The reader reverses all three steps and compares the result
  with the original message.
- `xstage_shards` counts batches of placements. The first SHA-256 byte
  selects a slot in a 64-bit occupancy map. On collision the allocator
  takes the first free slot. A binary search in the sorted index must
  agree with the rank of each occupied slot.

Independent Python references reproduce all 80 checksums. They use
libsodium for Ed25519 and X25519. Neither Python nor libsodium is needed
to run the benchmarks.

## Record handoffs

Each module times eight cases. An operation includes the checks at the
receiving end. All keys and messages are public test fixtures.

- `xtrail_badges` counts signed badges. CBOR encodes a role number and
  a byte string, including cases where their headers change width. The
  receiver verifies the Ed25519 signature, reads both fields and checks
  for the end of the document.
- `xtrail_chunks` counts HTTP/2 DATA frames. After exchanging SETTINGS,
  the sender fills a byte ring with a frame that wraps at the end of the
  ring. The receiver reads the frame in two parts, settles the flow
  control credit and checks the stream number and payload.
- `xtrail_directory` counts reverse DNS lookups without network I/O. It
  formats and parses an IPv4 address, writes an in-addr.arpa PTR question
  and reconstructs the address from the four decimal labels.
- `xtrail_events` counts CSV rows. A single field holds three log lines
  whose tags can contain commas and quotes. The reader fills a short
  output window, resumes and compares all three lines with the log.
- `xtrail_flags` counts batches of changes to a 128-slot bitmap. Base64
  carries two little-endian words. The receiver checks each bit, the
  population count and the first available slot.
- `xtrail_invoices` counts JSON invoices. The reader checks the unit
  price, quantity and total before issuing an HMAC-SHA512 receipt. The
  PBKDF2 key lengths cross the HMAC block boundary. The two iterations
  are for these fixtures only.
- `xtrail_joins` counts pairs of order and inventory indexes. A full
  outer join removes the lowest item number from one or both B-trees.
  The checksum includes both quantities, with zero for a missing entry,
  and the total number of units filled.
- `xtrail_lockers` counts in-memory files. The file name is associated
  data for ChaCha20-Poly1305. The reader checks a missing name and a
  short read before opening the complete record and comparing its bytes
  with the original message.
- `xtrail_meters` counts batches of 64 timers. The virtual clock advances
  to the first polling tick at or after each deadline. The checksum
  covers delivery order and lateness, including the minimum, lower
  median, 95th percentile and maximum of each sorted batch.
- `xtrail_uploads` counts streams read from memory in short chunks. The
  sender computes an incremental CRC-32, writes lowercase hex and retries
  short writes. The receiver decodes the stream and compares both the
  bytes and the checksum.

Independent Python references reproduce all 80 checksums. They use
libsodium for Ed25519, ChaCha20 and ChaCha20-Poly1305. Running the
benchmarks does not require Python or libsodium.

## Derived records and summaries

Each module times eight cases. The operation count includes the checks on
the derived record or summary. All keys and messages are public test
fixtures.

- `xview_beacons` counts signed broadcasts. A RESP bulk string carries
  an Ed25519 signature followed by the channel, sequence number and
  payload. The receiver checks the signature against the bytes read from
  the frame. The bulk length crosses from two decimal digits to three.
- `xview_cards` counts HTML previews of UTF-8 text. A byte limit can
  fall inside a multibyte character. The writer escapes the longest
  prefix of complete characters and wraps it in a span.
- `xview_catalog` counts files. Each entry in the file manifest is the
  SHA-256 digest of one page, including a short final page. The catalog
  stores the BLAKE2s digest of the manifest in Base64. An empty file has
  no pages.
- `xview_census` counts batches of 128 observations. A ring and a hash
  map track the number of distinct values and equal pairs in a sliding
  window. Draining the ring must leave the map and the pair count empty.
- `xview_deltas` counts batches of timestamps. The writer sorts each
  batch and stores the gaps from the previous timestamp in a CBOR array,
  starting at zero. The reader reconstructs every timestamp.
- `xview_frames` counts binary WebSocket frames. The server checks the
  ChaCha20-Poly1305 ciphertext against the ChaCha20 stream. The client
  reads the frame and authenticates the channel, length and sequence
  number before comparing the plaintext. Cases include both sides of the
  126-byte frame length transition.
- `xview_pages` counts paginated scans of a sparse B-tree. The first
  key on each page must match a lower-bound lookup. A bitmap checks
  that every row appears exactly once across all pages.
- `xview_tail` counts trace snapshots after 32 writes to an overwrite
  ring. The reader compares an incremental CRC-32 of the surviving
  payloads with the CRC-32 of their concatenation.
- `xview_ticks` counts runs of 128 timer deliveries. The virtual clock
  advances to each deadline and the scheduler sets the next deadline
  for that timer. The checksum covers the delivery order and the sorted
  counts per timer.
- `xview_zones` counts traffic summaries. Longest-prefix matching assigns
  128 IPv4 packets to three zones. Each CSV row contains the packet and
  byte counts for each zone.

Independent Python references reproduce all 80 checksums. They use
libsodium for Ed25519 and ChaCha20-Poly1305. The benchmarks do not
require Python or libsodium.

## Record conversion and classification

Each module times eight cases. One operation includes the checks on the
converted record or batch.

- `xwork_arguments` counts batches of decimal arguments. The reader visits
  the arguments in reverse order, retries a short copy, parses the full
  value and sorts the results. Cases cross decimal digit boundaries.
- `xwork_bands` counts batches of measurements. A sorted copy supplies
  the quartile cutoffs. A bitmap marks positions in the original batch
  that fall strictly outside the two cutoffs.
- `xwork_copies` counts groups of four log records. The reader drains a
  byte ring from different starting offsets, reads each hexadecimal
  value and checks the log level, tag and line ending.
- `xwork_digests` counts file prefixes read from memory. The receiver
  parses the hex SHA-512 digest as eight big-endian words and compares
  them to the original digest bytes.
- `xwork_escapes` counts configuration labels. The parser first runs out
  of string storage, then retries with the exact capacity. The label
  must survive a round trip through URI percent encoding.
- `xwork_flights` counts batches of 64 jobs. A fake host clock supplies
  arrival times. A virtual clock tracks the server's next free time.
  The summary includes total waiting time and the first longest wait.
- `xwork_groups` counts batches of jobs with one slab page per job. A
  B-tree orders the jobs by priority, then by arrival. Each completion
  releases its page and records the remaining allocation bitmap.
- `xwork_headers` counts length-prefixed frames containing CBOR byte
  strings. The reader takes two chunks, decodes the string and checks
  the payload before acknowledging the frame.
- `xwork_intervals` counts batches of intervals. Starts and stops use even
  keys. The same odd query markers appear in both sorted lists, just
  after events at the same tick. The difference between a marker's two
  ranks counts active intervals. A table of counts checks all 16 queries.
- `xwork_labels` counts excerpts from UTF-8 labels. An offset table maps
  scalar positions to byte ranges. The reader checks both the bytes
  and the scalar count after a Base64 round trip.

Independent Python references reproduce all 80 checksums. They compare
SHA-512 output with libsodium. The benchmarks do not require Python or
libsodium.

## Batch lookups and ordering

Each module times eight cases. One operation processes and checks a
whole batch.

- `ybatch_balances` counts batches of payments. A map tracks the sum and
  payment count for each account. The report ranks accounts by total
  and checks the sum and count against the input.
- `ybatch_cooldowns` counts runs of 128 requests. A timer clears each
  client's busy bit when the cooldown ends. A table of deadlines checks
  every admission decision.
- `ybatch_evictions` counts batches of 128 cache lookups. A ring selects
  the oldest entry on a miss when the cache is full. The cache returns
  its slab page before allocating a page for the new key.
- `ybatch_matches` counts batches of 32 timestamp queries. Two B-trees
  index samples in opposite orders. A pair of lower bounds finds the
  nearest sample and breaks ties in favor of the earlier timestamp.
- `ybatch_orders` counts batches of tickets. Sorting by priority preserves
  arrival order within a priority. A bitmap counts how many earlier
  tickets each ticket passes.

Independent Python references reproduce all 40 checksums. The benchmarks
do not require Python.

## Record boundaries and round trips

Each module times eight cases. One operation includes both writing and
reading the record.

- `ybatch_ranges` counts IPv4 prefixes. After a round trip through CIDR
  text, the reader tests the first and last address and their immediate
  neighbors. Cases include the entire address space and a single host.
- `ybatch_runs` counts byte strings. The encoder writes run lengths and
  values to a byte ring. The decoder checks the expanded bytes and
  CRC-32. Cases include an empty string and a full ring.
- `ybatch_scalars` counts UTF-8 strings. The reader sorts scalar values
  with their original positions, then copies the corresponding byte
  ranges in that order. The checksum covers the positions and the new
  string.
- `ybatch_stamps` counts records with a decimal identifier and a binary
  payload. The reader checks the identifier and decodes the Base64
  SHA-256 stamp. Record lengths cross block and padding boundaries.
- `ybatch_totals` counts invoices. Each line pairs a quantity with a
  unit price. The reader parses the tab-separated fields and checks
  the sum of the line totals against the final line.

Independent Python references reproduce all 40 checksums. They compare
SHA-256 output with libsodium. The benchmarks do not require Python or
libsodium.

## Grouping and reconstruction

Each module times eight cases. One operation processes the entire batch
or packet, including the checks on the result.

- `yflow_anagrams` counts batches of eight-letter words. A sorted copy
  supplies a key for each word. A map counts prior occurrences of that
  key to find the number of anagram pairs.
- `yflow_crawl` counts breadth-first searches. A ring holds pending
  vertices and a bitmap suppresses repeated visits. The checksum covers
  visit order, distance to each vertex and the maximum and total distance.
- `yflow_defrag` counts page compactions. A bitmap selects live pages.
  The reader follows the relocation table in reverse page order and
  compares each page with its original bytes.
- `yflow_edits` counts batches of B-tree updates. Each edit saves its key
  and previous value. After undoing a suffix of the edits, the reader
  checks every key against a map built from the retained prefix.
- `yflow_fragments` counts packet reassemblies. Fragments arrive in
  reverse order starting at a rotating offset. The receiver compares a
  duplicate with the first copy and checks the length and bytes of the
  completed packet. The checksum includes each fragment's CRC-32.

Independent Python references reproduce all 40 checksums. The benchmarks
do not require Python.

## Line formats, scheduling and framing

Each module times eight cases. One operation includes the checks on the
output or schedule.

- `yflow_hashlines` counts newline-delimited files. The reader hashes
  each line without its delimiter. It checks that hashing the same line
  in two pieces gives the same SHA-512 digest. Cases include blank lines.
- `yflow_hexrows` counts hex dumps. Each line starts with a hexadecimal
  address. The reader checks that the address matches the next output
  position before decoding the bytes. The last line may be short.
- `yflow_lanes` counts batches of jobs. A ring rotates unfinished jobs
  to the back of the queue after each time slice. A virtual clock tracks
  elapsed time and the scheduler sums each job's waiting time.
- `yflow_merges` counts batches of intervals. A sorted scan merges
  overlapping and adjacent intervals. A bitmap checks both the number
  of disjoint runs and their total length.
- `yflow_stuffing` counts binary frames. The sender escapes delimiter
  and escape bytes. The receiver decodes the frame from a byte ring
  and checks the recovered payload. Cases range from an empty payload
  to a frame that fills the ring.

Independent Python references reproduce all 40 checksums. They compare
SHA-512 output with libsodium. The benchmarks do not require Python or
libsodium.

## Grid regions, postings and weighted counts

Each module times eight cases. One operation processes one grid, posting
list or batch, including the checks on the result.

- `ymesh_cells` uses a queue and two bitmaps to find connected regions
  in a square grid. Only cells that share an edge count as neighbors.
  The checksum includes the area and perimeter of each region.
- `ymesh_deltas` sorts document IDs and writes the gaps as unsigned
  variable-length integers to a byte ring. The decoder checks each ID
  against the sorted list. Cases include duplicate IDs and gaps that
  take five bytes.
- `ymesh_fifo` fills orders from the oldest stock first. A sale can
  split a lot or consume several lots. The cost of the units sold and
  the cost of the remaining stock must add up to the purchase cost.
- `ymesh_groups` merges linked IDs under the smallest ID in each group.
  A bitmap tracks the remaining roots. A second pass counts members
  and checks each group size against the count recorded during merges.
- `ymesh_histogram` accumulates sample weights in a B-tree. A scan of
  the bins finds the minimum, quartiles and maximum. Each value must
  match the same rank in a sorted list that repeats samples by weight.

Independent Python references reproduce all 40 checksums. Running the
benchmarks does not require Python.

## Dependency levels, tree paths and byte sequences

Each module times eight cases. One operation includes the checks on a
complete graph, tree, row, image or text.

- `ymesh_levels` schedules jobs in a directed acyclic graph. Each job
  enters the queue when its last dependency clears. Its level is the
  length of the longest path to it. Cases include no dependencies and
  a graph where every job depends on all earlier jobs.
- `ymesh_paths` builds a complete binary tree of SHA-512 digests. It
  prefixes leaf data with `L` and each pair of child hashes with `B`.
  The reader selects a leaf and reconstructs the root from that leaf
  and its siblings along the path.
- `ymesh_quotes` writes a CSV row, reads each field and writes the row
  again in reverse column order. The fields can contain commas, quotes
  and line breaks. The checksum includes the CRC-32 of both rows.
- `ymesh_rects` computes the mean of each square patch in a grayscale
  image from four entries in a table of cumulative sums. The reader
  decodes the filtered pixels from Base64 and checks every byte.
- `ymesh_suffixes` orders the suffixes of a text by byte comparison.
  The longest prefix shared by adjacent suffixes identifies a longest
  repeated substring. The reader finds its first two occurrences,
  which can overlap. Ties go to the first substring in byte order.

Independent Python references reproduce all 40 checksums. They sum
patches directly, enumerate repeated substrings and compare SHA-512
output with libsodium. The benchmarks do not require Python or libsodium.

## Ranked ballots, planning and sequence comparisons

Each module times eight cases. One operation processes one input and
checks the result. Each case uses 64 inputs.

- `yorbit_ballots` counts ranked ballots until a candidate wins more
  than half the votes. Each ballot ranks all candidates in cyclic order,
  forward or backward. A bitmap excludes eliminated candidates. Ties
  for the fewest votes eliminate the highest candidate ID first.
- `yorbit_capacity` chooses a maximum-value subset of items that fits
  a weight limit. A bitmap records improvements at each capacity.
  Walking the bitmaps backward recovers the chosen items, their weight
  and their value. Equal scores keep the earlier choice.
- `yorbit_diffs` computes a longest common subsequence of two strings.
  It checks that the reconstructed bytes occur in order in both inputs.
  The checksum includes the insertion and deletion distance and the
  CRC-32 of the common bytes.
- `yorbit_forest` grows a minimum spanning tree from vertex zero.
  Each edge must join a new vertex to the visited set. The checksum
  includes the total cost and all edge weights in sorted order.
- `yorbit_medians` adds samples to a B-tree and removes expired ones.
  For each full window it finds the lower median and the sum of
  absolute deviations from that median.

Independent Python references reproduce all 40 checksums. They include
an exact-weight planner and a spanning tree built by merging components
in edge order. The benchmarks do not require Python.

## Bit planes, time slices and message streams

Each module times eight cases. One operation includes all the checks for
one batch of samples, jobs, symbols, messages or words.

- `yorbit_planes` packs integer samples into separate bit planes, with
  the first sample in the low bit of each plane. Each plane starts on
  a byte boundary. The decoder reassembles the samples and compares
  them with the original bytes. The checksum includes the CRC-32 of
  both representations.
- `yorbit_quanta` schedules jobs in a round-robin queue. All jobs arrive
  together. Each time slice adds to the waiting time of every other
  queued job. The checksum includes the completion order, completion
  times and total waiting time.
- `yorbit_ranks` encodes each symbol by its position in a list, then
  moves it to the front. A second list decodes the positions from a
  byte ring. The benchmark checks each symbol and the final list order.
- `yorbit_receipts` writes messages with one-byte lengths to a byte
  ring. The reader compares each payload with the original, then hashes
  the entire sequence of lengths and payloads with SHA-512. The length
  bytes distinguish empty messages from missing ones.
- `yorbit_wrap` fits as many whole words as possible on each line. It
  replaces spaces with line breaks without changing the buffer length.
  No input word is wider than the line limit.

Independent Python references reproduce all 40 checksums. They compute
completion times directly, derive symbol ranks from last occurrences
and check SHA-512 against both hashlib and libsodium. The benchmarks do
not require Python or libsodium.

## Block transforms and optimal plans

Each row measures 64 operations. One operation processes a whole block,
matrix chain, set of jobs or string. The final two numbers in the label
specify the input length and the case parameter.

- `ypack_blocks` applies the Burrows-Wheeler transform to a block of
  bytes. Rotations with equal contents sort by starting offset. The
  decoder uses the last column and the original block's row number to
  recover the block. Cases range from a one-symbol alphabet to 256
  possible byte values.
- `ypack_chains` minimizes the number of scalar multiplications for a
  chain of matrices with a given dimension limit. The checksum includes
  the minimum cost, dimensions and first optimal split of each subchain
  of two or more matrices.
- `ypack_choices` schedules jobs with a given duration limit to maximize
  total value. Jobs may touch but cannot overlap. On a tie the planner
  skips the later job. A backward pass selects the jobs and checks their
  combined value against the optimum.
- `ypack_columns` writes a block in rows of the given width and reads it
  in columns. The decoder accounts for short columns when the last row
  is incomplete. It checks the recovered block before the benchmark
  hashes the column order with SHA-512.
- `ypack_echoes` finds the longest palindrome centered at each byte and
  each gap between bytes. The checksum includes all lengths, the maximum
  and the number of centers that attain it. Cases vary the alphabet size.

Independent Python references reproduce all 40 checksums. They include a
recursive matrix-chain solver and a palindrome search that compares each
substring with its reverse. Both hashlib and libsodium check the SHA-512
digests. The benchmarks do not require Python or libsodium.

## Row filters, paths and codes

Each row measures 64 operations. The final two numbers in the label
specify the input length and the case parameter.

- `ypack_filters` encodes an image of the given height and width. Each
  row uses the left or upper neighbor as a predictor, choosing the
  smaller sum of absolute errors. Missing neighbors count as zero.
  Each row starts with a predictor tag followed by byte differences
  modulo 256. The decoder checks every pixel.
- `ypack_gaps` finds the wait for a strictly higher reading at every
  point in a repeating series. A second pass resolves waits across the
  end of the series. Zero marks readings that never see a higher value.
  Cases vary the number of possible levels.
- `ypack_hops` finds a minimum-cost route through eight columns, visiting
  one cell per row. The reach limits the sideways movement per step.
  On ties the planner prefers the leftmost predecessor and the leftmost
  final cell. It retraces the route to check each step and the total cost.
- `ypack_prefixes` builds a Huffman tree for a set of symbols with a
  given frequency limit. Ties favor the earlier node. The sum of merge
  weights must equal the total number of bits implied by the code
  lengths. A single symbol needs no bits.
- `ypack_towers` finds a longest strictly increasing subsequence of
  heights drawn from the given number of levels. For each length it
  keeps the lowest final height and retains the earlier index on ties.
  The checksum includes the chosen indices and heights.

Independent Python references reproduce all 40 checksums. They include
an exhaustive scan of circular waits, a shortest-path search and a
priority queue for building Huffman codes. The benchmarks do not
require Python.

## Sample layouts and binary records

Each row times 64 complete round trips. The last two numbers in the
label specify the input size and a layout or data parameter.

- `yrelay_braids` assigns samples to tracks by moving back and forth
  between the first and last track. A counting pass reserves a range
  for each track. The reader advances a cursor for each track to rebuild
  the stream. The benchmark hashes the packed tracks with SHA-512.
- `yrelay_cobs` frames a byte string using consistent overhead byte
  stuffing. The stride sets the spacing of zero bytes. A stride of zero
  produces none. The encoder starts a new block after 254 nonzero bytes
  and always writes a final code byte before the zero delimiter.
- `yrelay_decimal` packs integers starting near the given base. Each
  record starts with its digit count. Digit pairs share one byte, with
  the first digit in the high half. A final unpaired digit has a low
  half of 15. The reader checks this padding and parses the digits.
- `yrelay_diffs` encodes changes between samples drawn from the given
  number of levels. The initial value is zero. Zigzag coding maps each
  signed change to an unsigned number that fits in one or two base-128
  bytes. The decoder checks the length and range of each change.
- `yrelay_morton` packs an image of the given height and width in Morton
  order. The encoder interleaves the coordinate bits and skips cells
  outside the image. The reader separates these bits to restore the
  pixels. The benchmark hashes the packed image with SHA-512.

Independent Python references reproduce all 40 checksums. They sort
samples by track, split frames at zero bytes, and visit image quadrants
recursively. Both hashlib and libsodium check the SHA-512 digests. The
benchmarks do not require Python or libsodium.

## Load profiles, ranges and subtree sums

Each row measures 64 operations. One operation processes a complete set
of reservations, sample series, grid, terrain profile or tree. The last
two numbers give the input size and the case parameter.

- `yrelay_patches` accumulates reservations over 128 time slots. The
  duration limit controls the maximum requested length. Reservations
  stop at the end of the timeline. The scan records the first peak and
  checks the sum of slot loads against the total reserved unit time.
- `yrelay_peaks` finds the earliest maximum in every full window of the
  given width. A queue drops expired indices from the front and strictly
  smaller samples from the back. The checksum covers both the positions
  and the values of the maxima.
- `yrelay_plots` finds the largest rectangle of cells below a threshold
  ending at each row of a 16-column grid. The minimum column height
  across a span gives its usable height. Ties favor the leftmost span,
  then the narrowest one.
- `yrelay_pools` fills depressions in a terrain profile drawn from the
  given number of levels. Two scans advance inward from opposite ends,
  resolving the side with the lower rim. A pass over the depths counts
  pools and checks total water volume.
- `yrelay_trees` builds a complete tree with the given fanout. A traversal
  records the start and end of each subtree in preorder. The difference
  of two prefix sums gives the subtree weight. A separate bottom-up pass
  checks every weight.

Independent Python references reproduce all 40 checksums. They apply
reservations directly, search each window, enumerate row spans and
traverse the trees recursively. Running the benchmarks does not require
Python.

## Spiral images and sample encodings

Each row times 64 blocks. The last two numbers in the label give the
block length and the encoding parameter. For images they give the
height and width. The checksum folds a SHA-512 digest of each encoded
block. Decoding checks are part of the timed operation.

- `ysignal_coils` visits a rectangular image clockwise, one ring at a
  time. The reader calculates each pixel's offset from its distance to
  the nearest edge. Single rows and columns have no return leg.
- `ysignal_holes` drops samples below a cutoff. A bitmap precedes the
  remaining nonzero bytes. The reader checks that no padding bit names
  an absent position and that it consumes exactly the stored bytes.
- `ysignal_lifts` splits each pair into a base and a difference modulo
  256. The base adds half the unsigned difference, rounded down, to the
  first value. Each round acts only on the bases, including any unpaired
  final value. The inverse visits the rounds in reverse order.
- `ysignal_moves` encodes symbols as their current positions in an
  alphabet of the given size. The encoder moves each symbol to the
  front. The reader updates a table of positions instead, and checks
  the symbol at each rank and the final order.
- `ysignal_octets` packs fixed-width unsigned values, low bits first.
  One input may finish two output bytes. The reader uses individual bit
  offsets to check each value, including fields that cross byte boundaries.

Independent Python checks use matrix rotation for the spiral, timestamps
for the alphabet order and one integer for the packed bit stream. Both
hashlib and libsodium verify the digests. Neither is needed to run the
benchmarks.

## Sample transforms and segmentation

Each row times 64 complete series. The label ends with the input length
and a case parameter. The checksum folds the SHA-512 digest of each
result.

- `ysignal_rankcuts` builds a cumulative histogram over the given number
  of input levels. It maps the lowest observed level to zero and the
  highest to 255. A constant series maps to zero.
- `ysignal_segments` finds the smallest representation using blocks up to
  the given length. A three-byte header stores the length, minimum and
  bit width of the offsets from the minimum. Each block rounds the offset
  stream up to a byte boundary. Ties favor the shorter final block. The
  reader walks the plan backwards, checks that each offset fits and hashes
  the headers in that order.
- `ysignal_stairs` records the longest strictly alternating subsequence
  length for every prefix. The input parameter gives the number of
  levels. A continuing rise or fall replaces the latest endpoint, while
  a reversal adds one. Equal neighbors do neither.
- `ysignal_stencils` updates a binary ring for the given number of steps.
  Each new bit is its left neighbor XOR the OR of itself and its right
  neighbor. The result includes all population counts and the final ring.
- `ysignal_votes` chooses the most frequent symbol in a window of the
  given radius, clipped to the series. The smallest symbol wins a tie.
  A fresh count checks the winning frequency in the sliding histogram.

Independent Python references use direct rank counts, a recursive block
planner, a subsequence table, individual ring cells and a fresh histogram
per window. Both hashlib and libsodium check the digests. Running the
benchmarks does not require these tools.

## Pixel filters and neighborhood counts

Each row times 64 grayscale tiles. The last two numbers in the label
are the height and width in pixels. Both range from 1 to 16. One
operation generates a tile, transforms it and folds the SHA-512 digest
of the result into the checksum.

- `ytile_bayer` applies an 8 by 8 Bayer threshold pattern. The filter
  builds each threshold from three pairs of coordinate bits. It packs
  each row into bytes with the leftmost pixel in the low bit and zeros
  in the unused high bits.
- `ytile_contacts` uses the high three bits of each pixel as its level.
  It counts unordered pairs of levels across horizontal and vertical
  edges, including pairs of equal levels. The result stores the upper
  triangle of the count table as little-endian 16-bit values.
- `ytile_distances` marks pixels below 18 and the position given by the
  tile number modulo its size. Forward and backward scans compute the
  distance in horizontal and vertical steps to the nearest mark. A byte
  count checks that exactly the marked positions have zero distance.
- `ytile_edges` applies a Sobel filter in two passes. The filter repeats
  border pixels and sums the magnitudes of the horizontal and vertical
  responses. It divides that sum by eight and rounds ties up.
- `ytile_enlarge` inserts a pixel between neighbors on each axis. The
  horizontal pass keeps twice the interpolated value so the vertical
  pass can round once, with ties up. The reader checks that every
  original pixel survives at its doubled coordinates.

Independent Python references build the threshold matrix recursively,
count edges in both orientations, search all marks, apply both Sobel
kernels directly and average the contributing pixels. Both hashlib and
libsodium check the digests. Neither is needed to run the benchmarks.

## Tile projections, paths and rotations

One operation processes a grayscale tile and folds the SHA-512 digest
of the result into the checksum. Each row times 64 operations. The label
ends with the input height and width.

- `ytile_lines` counts pixels of value 192 or more on lines of the form
  `x + k*y = b`. For each integer `k` from -2 through 2 the histogram
  covers intercepts -30 through 45. Every bright pixel must contribute
  exactly one vote to each histogram.
- `ytile_maxima` keeps the highest four-bit level in each clipped 3 by 3
  neighborhood. Ties favor the first pixel in row order. Each surviving
  center stores its level plus one so zero can mark a rejected center.
- `ytile_pyramid` reduces each 2 by 2 block to its maximum, including
  partial blocks at the right and bottom. The output starts with the
  original tile and ends with the global maximum in a single pixel.
- `ytile_seams` finds a minimum-cost path from top to bottom. Each pixel
  costs its high six bits. Each step can move one column left or right
  or stay in the same column. Ties favor the leftmost final column,
  then the leftmost predecessor at each step back. The result stores
  the total cost and the path in top-to-bottom order.
- `ytile_turns` rotates the tile a quarter turn clockwise in place.
  A bitmap tracks the permutation cycles. The reader checks the number
  of moved pixels and maps every output coordinate back to the input.

Independent Python references enumerate each line and neighborhood,
scan the original blocks at each scale, compare complete paths on ties
and transpose the reversed rows. Both hashlib and libsodium check the
digests. Running the benchmarks does not require these tools.

## Undirected graph measurements

Each row builds 64 simple graphs and folds the SHA-512 digest of each
result into the checksum. The last two numbers in a label give the
vertex count and the edge threshold. Both range from 1 to 16. An edge
joins two different vertices when their sample modulo 16 is below the
threshold. A threshold of 16 gives a complete graph.

- `ywalk_colors` assigns the first available color to the vertex with
  the most distinct colors among its neighbors. Ties favor the higher
  degree, then the lower vertex number. The result stores the palette
  size and the color of each vertex.
- `ywalk_cores` removes a vertex of minimum remaining degree at each
  step. The highest such degree so far gives that vertex's core number.
  A second pass checks that a vertex with core number `k` has at least
  `k` neighbors with core number `k` or higher.
- `ywalk_cuts` counts components and disconnected pairs of vertices
  using reachability masks. It records both counts for the whole graph
  and for each possible single-vertex deletion.
- `ywalk_quads` counts cycles of length four. Each pair of common
  neighbors gives one cycle through two opposite vertices. Chords are
  allowed. The result stores the total and the count through each vertex
  as little-endian 16-bit integers.
- `ywalk_triads` records each vertex's degree and splits its unordered
  pairs of neighbors into adjacent and nonadjacent pairs. The adjacent
  pairs count triangles through the vertex.

Independent Python references track sets of colors, prune vertices at
successive degree thresholds, merge components and enumerate cycles
and pairs. Both hashlib and libsodium check the result digests. Neither
is needed to run the benchmarks.

## Directed routes

Each row builds 64 directed graphs without self-loops. The label ends
with the vertex count and the edge threshold, both from 1 to 16. Each
ordered pair has a sample from 0 to 250. An arc exists if the remainder
on division by 16 is below the threshold. Its weight is one plus the
integer quotient. Each operation folds the SHA-512 digest of the result
into the checksum.

- `ywire_closure` computes reachable sets by admitting one intermediate
  vertex at a time. A vertex reaches itself only through a nonempty
  cycle. Each row of the result contains a little-endian 16-bit mask
  and its population.
- `ywire_latency` treats weights as delays. It records the least total
  delay between every ordered pair, with zero on the diagonal and 255
  for unreachable vertices. A simple path costs at most 240.
- `ywire_paths` ignores weights. A breadth-first search counts shortest
  paths from the sample number modulo the vertex count. Each entry gives
  the hop count and a little-endian 16-bit path count. An unreachable
  vertex has hop count 255 and no paths.
- `ywire_sinks` intersects forward and backward searches to find strongly
  connected components. Each vertex records the lowest vertex number
  in its component and whether the component has no outgoing arc to
  any other component.
- `ywire_widths` treats weights as capacities. A path can carry only as
  much as its narrowest arc. Starting at the sample number modulo the
  vertex count, the search fixes the greatest available capacity first.
  The result uses 255 for the source and zero for unreachable vertices.

Independent Python references use queue searches, a priority queue,
level counts, mutual reachability and capacity thresholds. Both hashlib
and libsodium check the result digests. Neither is needed to run the
benchmarks.

## Word structure

Each row processes 64 words. The last two numbers in the label give the
length in bytes from 1 to 64 and the alphabet size from 1 to 16. The
samples include periodic words and palindromes. Each operation folds the
SHA-512 digest of its result into the checksum.

- `yword_borders` records a border length for every nonempty prefix.
  A border is a shorter prefix that is also a suffix. On a mismatch the
  search follows links to shorter borders to find the longest match.
- `yword_factors` splits the word into Lyndon words in nonincreasing
  byte order. Each factor is smaller than all its nonempty proper
  suffixes. The result stores the factor lengths in order.
- `yword_mirrors` finds the longest palindrome centered at each byte
  and at the gap after it. A byte center counts the center and the pairs
  around it. A gap counts only the pairs.
- `yword_rotations` compares cyclic shifts. A mismatch rules out a run
  of candidates as long as the matched prefix plus one. The result gives
  the lowest starting index of a least rotation and the rotated bytes.
- `yword_windows` records the length of the longest suffix of distinct
  bytes for each nonempty prefix. A reverse search checks the previous
  position of each byte before the window advances.

Independent Python references compare prefix and suffix slices, remove
least suffixes, enumerate palindromes and rotations, and scan sets of
bytes. Both hashlib and libsodium check the result digests. Neither is
needed to run the benchmarks.

## Word pairs

Each row processes 64 pairs of equal-length words. As in the word
structure benchmarks, the label ends with the length and alphabet size.
The second word can be a rotation, the reverse, a copy with one symbol
advanced modulo the alphabet size or a separately generated word. Each
operation folds the SHA-512 digest of its result into the checksum.

- `ywork_align` computes the edit distance from the first word to every
  prefix of the second, including the empty prefix. Insertions, deletions
  and substitutions cost one. A single row holds the distances.
- `ywork_blocks` records the longest suffix of each nonempty prefix of
  the second word that occurs as a contiguous block in the first. Each
  result byte gives the length in bytes. Updating the lengths from right
  to left keeps the previous row's diagonal available.
- `ywork_covers` scans the first word for a target from the start of the
  second. The target length cycles from one to four, capped at the word
  length. For each nonempty prefix the result gives the shortest suffix
  length covering all target symbols with their multiplicities. Zero
  means no such suffix exists.
- `ywork_offsets` counts equal positions at every cyclic left shift of
  the second word. It rotates a bitmap per symbol. The sum of counts must
  equal the number of matching pairs of positions across the two words.
- `ywork_ways` uses the same target as `ywork_covers`. For each nonempty
  prefix of the first word it counts the increasing index sequences that
  spell the target. It writes each count as a little-endian 32-bit integer.
  The largest possible count is 635,376 ways to choose four of 64 indices.

Independent Python references solve smaller edit problems recursively,
search for byte slices, count symbols in suffixes, rotate the second
word and sum over possible last indices. Both hashlib and libsodium
check the result digests. Neither is needed to run the benchmarks.

## Tree paths and branching

Each row builds and processes 64 rooted trees. The last two numbers in
its label give the vertex count from 1 to 32 and the span from 1 to 16.
Vertex zero is the root. Every parent has a lower number than its
children, so a reverse scan visits children before their parents.
Samples include paths, stars and trees with a fixed branching factor
equal to the span. In other samples each parent comes from the previous
span of vertices, or all earlier vertices if there are fewer. Each
operation folds the SHA-512 digest of its result into the checksum.

- `yyard_ancestors` pairs each vertex with a query vertex. Five rows of
  ancestor links allow jumps of 1, 2, 4, 8 and 16 edges. Each answer
  gives the lowest common ancestor and the distance between the pair.
- `yyard_branches` assigns order one to leaves. Each parent takes the
  highest child order, adding one if two or more children share it.
- `yyard_centers` finds a centroid of every subtree. It descends into
  a child containing more than half the original subtree until none
  qualifies. If there are two centroids, this picks the one closer to
  the subtree root.
- `yyard_distances` writes the sum of distances from each vertex as a
  little-endian 16-bit integer. Moving the root to a child shortens the
  distance to each vertex in that child's subtree by one and lengthens
  every other distance by one.
- `yyard_extremes` records the greatest distance from each vertex. The
  two longest downward paths through distinct children let each child
  use the best path that does not pass through itself.

Independent Python references compare paths to the root, sort child
orders, count components after removing each candidate centroid and
run breadth-first searches. Both hashlib and libsodium check the result
digests. Neither is needed to run the benchmarks.

## Tree decompositions and selections

Each row times 64 operations on the same trees as the tree path
benchmarks. The label format and checksum method are the same.

- `yyard_heavy` extends a chain through the child with the largest
  subtree, breaking ties by the lowest vertex number. Other children
  start new chains. Each vertex records its chain head and its distance
  from the head.
- `yyard_independent` selects a maximum-weight set of vertices with no
  adjacent pair. A reverse scan scores each subtree with and without its
  root. A forward scan reconstructs the choices, skipping the root on a
  tie. The result holds a little-endian 16-bit total and a byte per
  vertex indicating membership.
- `yyard_matching` visits vertices in descending order, pairing each with
  its parent if both are free. The selected parents cover every edge.
  The program checks that the cover has as many vertices as the matching
  has edges, so no larger matching exists. The result gives each vertex's
  partner or the vertex count if unpaired.
- `yyard_removals` removes the lowest-numbered leaf at each step. A byte
  search finds degree one. The XOR of the remaining neighbors then gives
  the leaf's sole neighbor. The result lists these pairs followed by the
  last vertex.
- `yyard_shapes` groups subtrees by shape, ignoring child order. Each
  vertex counts children of each known shape. Equal count vectors share
  an identifier, assigned on first encounter in descending vertex order.

Independent Python references follow the largest subtrees recursively,
compare selections of children and grandchildren, solve matching by
subtree, remove leaves from neighbor sets and compare nested tuples.
Both hashlib and libsodium check the result digests. Neither is needed
to run the benchmarks.

## Integer point sets and paths

Each `yzone-<operation>-<n>-<span>` row times 64 samples of 1 to 32
points. Each coordinate ranges from zero through `span - 1`, with a
maximum span of 16. The samples include row-major grids, diagonals,
repeated corners and scattered points. Equal points retain separate
indices unless noted. A point fits in one byte, with x in the high
four bits and y in the low four. Each sample hashes its result bytes
in input order with SHA-512. The row checksum starts at one, XORs in
each digest byte in turn and multiplies by 1099511628211 modulo 2^64
after each XOR.

- `yzone_boxes` combines prefix and suffix extrema to find the bounding
  box left after deleting each point. It records the lower left and
  upper right corners, both zero for an empty box.
- `yzone_chains` sorts by coordinates and finds the longest chain ending
  at each point with both coordinates strictly increasing. It records
  the length and the lowest original index of an optimal predecessor,
  or `n` if there is none.
- `yzone_corners` tabulates squared distances. For each vertex it counts
  unordered pairs of other indices forming a right angle there, using
  the Pythagorean identity and excluding zero-length legs. Counts are
  little-endian 16-bit integers.
- `yzone_crossings` joins consecutive points and closes the path. Each
  edge counts proper crossings with other edges. Its endpoints must be
  on opposite sides of the other edge's line and vice versa. A turn is
  coded as zero for collinear points, one for left and two for right,
  so a pair sums to three only for opposite sides.
- `yzone_diameters` finds the farthest Manhattan distance from each
  point using the extrema of x + y and x - y. Adding the span to each
  difference keeps both projections unsigned without changing distances.

Independent Python references rebuild boxes after each deletion, search
chains recursively, use dot products for angles, solve for intersection
parameters and scan all pairs for Manhattan distances. Both hashlib
and libsodium check the digests. Neither is needed to run the benchmarks.

## Hulls, alignments and neighborhoods

These rows use the same points, labels and checksums as the point set
benchmarks. Only the convex hull changes the output order.

- `yzone_hulls` sorts the coordinates and builds two monotone paths.
  Removing each non-left turn drops collinear points inside an edge.
  The result lists distinct hull vertices counterclockwise from the
  lexicographically smallest point. A collinear set yields its two
  endpoints, or a single point if all coordinates coincide.
- `yzone_lines` finds the largest number of input points on a line
  through each point. Two distinct positions determine the line.
  Repeated positions count toward the total, even when all coincide.
- `yzone_nearest` compares each unordered pair once. For each point it
  records the squared Euclidean distance to the nearest other point
  as a little-endian 16-bit integer, followed by the lowest index at
  that distance. A singleton records distance zero and index `n`.
- `yzone_squares` uses a bitmap to test the other three corners of
  each axis-aligned square with the current point at the lower left.
  It records the number of distinct side lengths and the largest,
  both zero when no square fits.
- `yzone_voronoi` assigns each grid location to the closest point by
  squared Euclidean distance, breaking ties by lowest index. Each
  point records unique wins and wins by tie-break as two little-endian
  16-bit counts. Their sum over all points must equal the grid area.

Independent Python references wrap the hull one edge at a time, count
reduced directions, search for neighbors from each point, match square
diagonals in a set and count repeated minima on the grid. Both hashlib
and libsodium check the digests. Neither is needed to run the benchmarks.

## Scheduling and covering intervals

Each `zspan-<operation>-<n>-<span>` row times 64 samples of 1 to 32
intervals on a timeline of 1 to 16 ticks. Intervals include the start
and exclude the stop. Each covers at least one tick. The samples mix
unit intervals, nested intervals, gaps and arbitrary endpoints. Equal
intervals have distinct indices. Weights range from 1 through 15.
The high four bits of each interval store the first covered tick and
the low four bits store the last covered tick.

Results use one byte per field unless noted. Ticks and indices start at
zero. Each sample hashes its result bytes with SHA-512. Starting at one,
the row checksum XORs in each digest byte in order and multiplies by
1099511628211 modulo 2^64 after each XOR.

- `zspan_assign` assigns at most one interval to each tick. Among the
  unassigned intervals covering that tick, it takes the earliest stop,
  breaking ties by lowest index. A bitmap tracks prior assignments.
  The result gives the number served, then one index per tick or `n` for
  an idle tick.
- `zspan_bridge` extends coverage from each end of the timeline. At the
  first uncovered tick it chooses the farthest reachable endpoint.
  For each tick it records the minimum numbers of intervals needed to
  cover the prefix and suffix including that tick. Zero means impossible.
- `zspan_gains` finds a maximum-weight set of disjoint intervals in
  every prefix of the timeline. It compares the previous optimum with
  taking each interval ending at the current boundary. Each tick records
  the best weight and the fewest intervals achieving it.
- `zspan_points` selects the last tick of the first interval that would
  otherwise end without a selected tick. This gives a minimum set of
  ticks meeting all intervals. It records the size of the set and the
  first selected tick in each interval, in input order.
- `zspan_rooms` sorts by start and input index, then assigns the lowest
  free room. An interval can reuse a room as soon as the previous one
  stops. The result records the room count, checked against the peak
  number in use, and each interval's room in input order.

Independent Python references use deadline and room queues, solve each
coverage direction by prefix costs and search schedules and tick sets
recursively. Both hashlib and libsodium check the result digests. Neither
is needed to run the benchmarks.

## Interval overlap and visibility

The `ztime-<operation>-<n>-<span>` rows use the same intervals, weights
and checksums as the scheduling benchmarks. Each interval contributes
one record in input order. Touching at a boundary is not an overlap.

- `ztime_bands` sorts by start and tracks the farthest stop of the
  current group. Intervals linked by a chain of overlaps belong to the
  same group. Each record gives its start, exclusive stop and size.
- `ztime_loads` removes each interval in turn from the sum of active
  weights. A table of range maxima lets the benchmark subtract the
  weight only from the peak inside the interval, then compare that
  peak with those on either side. Each key ranks larger loads first,
  then earlier ticks. Zero is reserved for empty ranges. Each record
  gives the remaining peak as a little-endian 16-bit integer and its
  earliest tick.
- `ztime_owners` counts active intervals and tracks the XOR of their
  indices. When only one interval is active, the XOR identifies it.
  Each record gives the total number of ticks covered exclusively by
  that interval and its longest consecutive run of such ticks.
- `ztime_paint` paints intervals in input order, with later intervals
  hiding earlier ones. A reverse scan masks out ticks already painted
  and counts starts of visible runs by shifting the remaining bits.
  Each record gives the visible tick count and number of runs.
- `ztime_pairs` counts other intervals overlapping each interval from
  cumulative starts and stops. The area under the active count gives
  the total overlap with all other intervals after subtracting the
  interval's own length. Each record gives the count and the total
  overlap in ticks as a little-endian 16-bit integer.

Independent Python references join overlapping pairs into groups, sum
loads after each deletion, subtract sets of ticks, repaint each tick
and intersect every pair directly. Both hashlib and libsodium check the
digests. Neither is needed to run the benchmarks.

## Trends in reading series

Each `ztrend-<operation>-<n>-<levels>` row processes 64 series of `n`
readings. Lengths range from 1 to 64. The values run from zero through
`levels - 1` with at most 16 levels. The inputs include ramps, plateaus,
alternating values, mirrored series and repeated cycles. Each operation
folds the SHA-512 digest of one result into the row checksum. Pair and
triple counts, repair costs and trading profits are little-endian 16-bit
integers. All other fields are single bytes.

- `ztrend_bitonic` finds the longest subsequence with its peak at each
  position. It must rise strictly before the peak and fall strictly
  afterward. Either side can be empty. The result combines lengths from
  opposite scans and counts the peak only once.
- `ztrend_inversions` counts strictly decreasing pairs and triples of
  readings in each prefix. Two Fenwick trees use reversed ranks so a
  prefix query counts larger values. One stores individual readings
  and the other stores pairs by their last value.
- `ztrend_progressions` records the longest arithmetic subsequence ending
  at each position. A table tracks 31 possible signed differences per
  position. The result stores each length followed by the difference
  plus 15. Ties favor the smaller difference. A singleton uses zero.
- `ztrend_repairs` finds the minimum total absolute change needed to make
  each prefix nondecreasing. The previous level must not exceed the
  current one. A running minimum over eligible costs lets the table
  update in place.
- `ztrend_trades` treats readings as daily prices. Each prefix reports
  the maximum profit from buying and selling one unit at a time. A sale
  requires a day off before the next purchase. The balance while holding
  a unit includes a bias of `levels` to avoid unsigned underflow.

Independent Python references use binary searches for the two slopes,
count larger predecessors directly, group progressions by value, repair
prefixes with a heap and try every earlier purchase for each sale. Both
hashlib and libsodium check the digests. Neither is needed to run the
benchmarks.

## Contiguous reading ranges

Each `zvalue-<operation>-<n>-<levels>` row uses the same 64 series and
checksum calculation as the trend benchmarks. Each series produces one
record per nonempty prefix in increasing order of length, except in
`zvalue_partitions`.

- `zvalue_circles` subtracts `floor(levels / 2)` from each reading and
  treats each prefix as a ring. The best nonempty sum is the maximum
  contiguous sum or the total minus the minimum contiguous sum. The
  latter cannot win by omitting the whole ring. Each record stores the
  best sum plus 512 as a little-endian 16-bit integer.
- `zvalue_divisible` tracks prefix sums modulo seven. Earlier occurrences
  of the current remainder count nonempty suffixes with sum divisible by
  seven. The result gives the count and the length of the longest such
  suffix as two bytes. Both are zero when none qualifies.
- `zvalue_missing` finds the smallest absent nonnegative integer in the
  last few readings. The window width cycles from 1 to 16 across series
  and is capped at the prefix length. Counts determine when to clear a
  bit as an old reading leaves the window. Each record is one byte.
- `zvalue_partitions` splits a series into as many pieces as possible
  without letting any value occur in more than one piece. Each piece
  ends at the farthest last occurrence of the values it contains. The
  result gives its length and number of distinct values as two bytes.
- `zvalue_ranges` sums the differences between maximum and minimum over
  all nonempty suffixes. Links to a previous larger or smaller reading
  let each scan reuse the totals for longer suffixes. Each record is a
  little-endian 16-bit integer.

Independent Python references compare prefix sums, enumerate suffixes,
find missing values by set subtraction and cut where the two sides
have disjoint sets of values. Both hashlib and libsodium check the
digests. Neither is needed to run the benchmarks.

## Water and visibility on square maps

Each `zwater-<operation>-<n>-<levels>` row processes 64 maps of `n` by `n`
cells. Heights range from zero through `levels - 1`. The maps include
concentric steps, checkerboards, ramps and flat ground. Cells must share
an edge to be neighbors. Cell indices start at zero in row order. Results
use one byte per field except for the coastline length. Each operation
folds the SHA-512 digest of each result into the row checksum.

- `zwater_basins` routes one unit of water from each cell to its lowest
  strictly lower neighbor. Ties favor the lower index. A cell without a
  lower neighbor keeps the water. An uphill pass finds the final sink
  for each cell. A downhill pass counts units passing through or ending
  at each cell, including its own unit. Each cell records its sink index
  and count.
- `zwater_coasts` floods cells at or below each water level in ascending
  order. A queue finds the flooded cells connected to the map boundary.
  Each level records the area outside that sea, including inland lakes,
  and the coastline length as a little-endian 16-bit integer. The length
  counts edges of land against the sea or the outside of the map.
- `zwater_filling` fills depressions until water can escape to the map
  boundary. A queue with one bucket per height expands from the lowest
  available surface. Each cell records its surface height and water depth.
- `zwater_horizons` counts visible cells looking north, east, south and
  west from each cell. A cell is visible if its slope strictly exceeds
  every nearer slope in that direction. Adding 16 to all slopes lets
  the scan compare them with unsigned products.
- `zwater_islands` adds land one height at a time from highest to lowest.
  It joins adjacent regions by attaching the smaller tree to the larger
  one. Each link at least doubles the size of the attached region, so
  at most seven links lead to the root on a map of up to 144 cells.
  Each height records the number of regions and the largest area.

Independent Python references follow individual water paths, find regions
by searching from each unvisited cell, fill lakes before measuring the
coast, relax surface heights until stable and test lines of sight against
each intervening cell. Both hashlib and libsodium check the digests.
Neither is needed to run the benchmarks.

## Job completion and machine loads

Each `zwork-<operation>-<n>-<ticks>` row processes 64 lists of `n` jobs.
Each job has a duration from 1 to `ticks` and some operations use a
second value in the same range. Lists include constant times, opposite
ramps, alternating extremes and equal pairs. Job indices start at zero.
Results use one byte per index or count and little-endian 16-bit integers
for times, including weighted times. Each operation folds the SHA-512
digest of each result into the row checksum.

- `zwork_batches` runs consecutive jobs together. A batch takes a setup
  time of 2 to 9 ticks plus its longest duration. Capacity ranges from
  1 to 8 jobs. Each prefix records the least total time and the shortest
  final batch achieving it, measured in jobs.
- `zwork_flow` passes every job through two machines in the same order.
  Each machine processes one job at a time. To minimize the last finish
  time, jobs no slower on the first machine go first in increasing order
  of first duration. The rest follow in decreasing order of second
  duration. Ties keep input order. Each record gives the job index and
  finish time on the second machine.
- `zwork_promises` visits jobs by deadline, breaking ties by index. The
  deadline is three times the job index plus the second value. When a
  job would finish late, the scheduler drops a longest job from the
  current set. Each prefix records the newly considered index, maximum
  number of jobs that can finish on time and total time of the kept jobs.
- `zwork_scales` splits each prefix across two identical machines. A
  bitmap tracks reachable loads on one machine. The largest load at or
  below half the total gives the best split. Each prefix records the
  heavier load and the difference between the loads.
- `zwork_weights` minimizes the sum of weighted finish times on a single
  machine. It ranks jobs by increasing duration divided by weight, using
  cross products and breaking ties by index. Each record gives the job
  index and finish time multiplied by its weight, the second value.

Independent Python references extend batches forward, sort by machine
times or exact ratios, compute least completion times by job count and
track attainable loads with sets. For lists up to six jobs they also
check both ordering rules against every permutation. Both hashlib and
libsodium check the digests. Neither is needed to run the benchmarks.

## Placements and paths on square boards

Each `zxboard-<operation>-<n>-<density>` row uses 64 boards of `n` by `n`
squares. The first four have all squares open, none open, just the main
diagonal open and a checkerboard open. The others open a square when its
generated value from 0 to 15 is below `density`. A closed square cannot
hold a piece and does not block attacks. The checksum folds the SHA-512
digest of each board's result. Counts use little-endian 64-bit integers
unless specified otherwise.

- `zxboard_dominoes` counts tilings of every prefix of whole rows with
  horizontal and vertical dominoes. A sliding bitmap tracks reservations
  in the next `n` squares. At the end of a row only the empty bitmap
  counts toward that prefix. An empty board has one tiling.
- `zxboard_kings` lists row masks with no adjacent kings. For each mask
  it combines the best placements in compatible preceding rows. Each row
  records the maximum number of nonattacking kings through that row as
  one byte and the number of placements attaining it.
- `zxboard_knights` searches from the first open square in row order.
  Each square records one plus the fewest moves to reach it as one byte
  and the number of shortest paths. Both fields are zero for closed or
  unreachable squares.
- `zxboard_queens` places one queen per row and counts legal placements
  through each row as 16-bit integers. The search tries a placement once
  and backtracks once per nonfinal prefix. On an open 8 by 8 board it
  tries 2,056 placements, including 92 complete ones. With the final
  return this takes 4,021 turns. Smaller boards and closing squares can
  only remove branches.
- `zxboard_rooks` counts placements by occupied columns. Visiting masks
  in descending order prevents two rooks from using the same row. Each
  row records the maximum number of nonattacking rooks through that row
  as one byte and the number of placements attaining it.

Independent Python references cover the first remaining square with a
pair, recurse on sets of free rows or columns, compare queen coordinates
and count shortest paths one distance at a time. Both hashlib and
libsodium check the digests. Neither is needed to run the benchmarks.

## Permutation order and rearrangements

Each `zxorder-<operation>-<n>-<salt>` row processes 64 permutations of
zero through `n - 1`. The first four are the identity, a reversal, a
one-place left rotation and a swap of each adjacent pair. The remaining
samples use a backward shuffle with the sample number and salt choosing
the swap partners. Each operation folds the SHA-512 digest of each result
into the row checksum. Each field is one byte except for the rank.

- `zxorder_cartesian` maintains the right spine of the minimum Cartesian
  tree as it appends each value. In each subtree the smallest value is
  the root. Earlier positions go to its left and later ones to its right.
  Each position records its parent index and depth. The root records `n`
  and zero.
- `zxorder_flips` sorts by prefix reversal. It places each remaining
  maximum at the end of the unsorted prefix, first bringing it to the
  front if necessary. The result gives the number of reversals followed
  by their lengths in execution order.
- `zxorder_jumps` counts smaller values to the right to compute the
  zero-based lexicographic rank. It advances the rank by `n + 1`, wrapping
  modulo `n!`, then selects unused values to recover the permutation at
  that rank. The result gives the original rank as a little-endian 64-bit
  integer followed by the new permutation.
- `zxorder_orbits` decomposes the permutation into cycles. Each position
  records the least index in its cycle, the cycle length and the index
  reached after applying the permutation `n * n + 1` times.
- `zxorder_rounds` counts left-to-right scans needed to collect all values
  in increasing order. A new scan starts when a value precedes its
  predecessor. At each position `j` the program swaps the entries at `j`
  and `p[j]`. It updates only the predecessor pairs touching a moved
  value. The result gives the initial scan count and the count after
  each swap, including swaps that leave the permutation unchanged.

Independent Python references split trees at minima, replay reversals,
step to the next permutation repeatedly, compose permutations and scan
for the next required value. Both hashlib and libsodium check the digests.
Neither is needed to run the benchmarks.

## Parenthesis streams

Each `zxparen-<operation>-<n>-<salt>` row processes 64 strings of even
length `n`. The first six strings have only opens, only closes, alternating
pairs or two equal runs. Both orders occur for the pairs and runs. The
sample number, position and salt determine the remaining strings. Each
sample contributes the SHA-512 digest of its result to the row checksum.
Positions start at zero. Fields occupy one byte unless noted otherwise.

- `zxparen_mates` stacks unmatched opens. Each close pairs with the most
  recent pending open, if any. The result records the partner position
  of every character, with `n` for an unmatched character.
- `zxparen_repairs` balances the string with the fewest changes of
  direction. It changes a close if no open is pending and changes an
  open if half the output characters are already opens. Ties favor
  keeping the original character at the first difference. The result
  gives the number of changes followed by the repaired ASCII string.
- `zxparen_rotations` combines prefix and suffix minima of the running
  balance. For each left rotation from zero through `n - 1`, the result
  gives the fewest opens to prepend and closes to append for balance.
- `zxparen_selections` counts nonempty balanced subsequences of every
  nonempty prefix. Distinct sets of selected positions count separately.
  The program updates counts by unmatched depth in place and records
  the depth-zero count as a little-endian 32-bit integer.
- `zxparen_windows` records the longest balanced suffix length at each
  position. A close can extend a preceding balanced region by matching
  the open just before it. The last two bytes give the start and length
  of the earliest longest balanced substring, or `n` and zero if none
  exists.

Independent Python checks search forward for mates, minimize edits over
all feasible depths, cancel adjacent pairs in rotations and substrings,
and count selections by their first matched pair. They also cover all
1,024 strings of length ten. Python and libsodium check the digests and
are not needed to run the benchmarks.

## Interval decisions

Each `zxsplit-<operation>-<n>-<salt>` row processes 64 sequences of `n`
three-bit values. The first five are all zeros, all sevens, a counter
starting at zero modulo eight, its reversal and alternating zeros and
sevens. Later sequences depend on the sample number, position and salt.
Each program fills a table of half-open intervals in increasing order of
length. It folds the SHA-512 digest of each result into the row checksum.
Prefix results start with length one. All 16-bit fields are little-endian.

- `zxsplit_chords` places the values on a circle in input order. A chord
  scores the squared difference between its endpoints. Chords cannot
  cross or share endpoints. The first point can stay free or pair with
  a later point, leaving two independent intervals. Each prefix records
  its maximum score in 16 bits.
- `zxsplit_duels` gives each position a prize worth its value plus one.
  Two players take turns collecting a prize from either end. Each
  maximizes their own total and chooses the left end on ties. The result
  gives both totals in turn order followed by the original zero-based
  positions in play order. Each field occupies one byte.
- `zxsplit_fusions` treats each value plus one as a pile weight. Combining
  two adjacent piles costs their combined weight. The program tries every
  split for the final merge and records the minimum cost to merge each
  prefix into one pile in 16 bits.
- `zxsplit_logic` reads the low bit as a Boolean and the upper two bits
  as the operator before the next value. Codes zero through three mean
  AND, OR, exclusive OR and implication. The last operator in each prefix
  is unused. Each prefix records two 16-bit counts of full binary
  parenthesizations, first those yielding true and then those yielding
  false.
- `zxsplit_paint` reads the low two bits as a color. A stroke paints
  one contiguous interval a single color and can cover earlier strokes.
  Each prefix records the minimum number of strokes needed to reproduce
  it on a blank strip in one byte.

Independent Python checks enumerate noncrossing matchings and expression
shapes, play both sides of the game, try adjacent merges and erase runs
of color. The checks include all 1,024 length-five sequences over zero,
three, five and six. Python and libsodium check the digests and are not
needed to run the benchmarks.

## Finite-state decisions

Each `zxstate-<operation>-<n>-<salt>` row processes 64 sequences of `n`
three-bit digits. The first six are all zeros, all sevens, an increasing
counter modulo eight, its reversal, alternating zeros and sevens, and a
counter that advances every third digit. The sample number, position
and salt determine the remaining sequences. Each sample contributes
the SHA-512 digest of its result to the row checksum. Prefixes begin
at length one. Fields wider than one byte use little-endian order.

- `zxstate_codes` splits decimal digits into octets from 0 through 255.
  Only a single zero may start with zero. For each prefix it tries the
  last one, two or three digits and records the number of valid splits
  in 16 bits and the fewest octets in one byte.
- `zxstate_dials` moves two pointers around an eight-position dial.
  They start at zero and four. Either pointer can move to the requested
  digit in either direction, at a cost of one per position. Pointers may
  meet or pass. After each request the program keeps the cheapest cost
  for each idle pointer position and records the minimum in one byte.
- `zxstate_lamps` switches off a ring of lamps. A digit gives the initial
  state in its low bit and the cost to press that switch in its upper
  bits plus one. Each press toggles the lamp and its two neighbors. The
  first two switches determine all later presses. The result gives the
  lowest cost in one byte and the smallest 16-bit press mask at that
  cost. Bit zero denotes the first switch. An impossible ring gives
  cost 255 and mask zero.
- `zxstate_lanes` counts paths through three lanes. Set bits block lanes.
  A path can start in any open lane and stay or move to an adjacent
  lane at each step. Each prefix records the number of paths in 32 bits.
- `zxstate_repairs` reads each low bit as a binary digit, most significant
  first. Changing a bit costs one plus the upper two bits. Each prefix
  records the minimum cost of making the value divisible by five in one
  byte, then the smallest corrected value at that cost in 16 bits. A
  table keeps one candidate for each remainder.

Independent Python references split from the left, track both pointers,
try all switch masks, count paths backwards and enumerate multiples of
five. They also check all 1,024 length-five sequences over zero, three,
five and six. Python and libsodium check the digests and are not needed
to run the benchmarks.

## Stack operations on digit streams

The `zxtape-<operation>-<n>-<salt>` rows use the same 64 input sequences
and digest convention as the finite-state benchmarks. Each result field
occupies one byte. Positions start at zero.

- `zxtape_crush` removes three equal digits whenever a new digit completes
  a triple at the top of the stack. It records the depth after each
  arrival followed by the surviving digits from bottom to top.
- `zxtape_ramps` finds the widest ramp for each required rise from zero
  through seven. A ramp starts and ends at positions in order, possibly
  the same position. Its rise is the last digit minus the first and its
  width is the difference in positions. A reverse scan matches each new
  prefix minimum with its farthest qualifying end. The result gives the
  earliest start among the widest ramps and the width, or `n` and zero
  if no ramp qualifies.
- `zxtape_skyline` reads the digits as heights of unit-width columns. For
  each prefix it records the fewest nonoverlapping rectangles that tile
  the skyline. A drop retires all taller active levels. A new positive
  level needs another rectangle only if it is not already active.
- `zxtape_successors` scans twice around a circle. Each digit resolves
  pending smaller digits on the stack. The result gives the forward
  distance from each position to the first strictly larger digit, or
  zero if there is none.
- `zxtape_train` routes digits through a single last-in, first-out siding.
  Each move either pushes the next input or sends the top digit to the
  output. Comparing the top with the minimum unread digit gives the
  lexicographically smallest possible output.

Independent Python references erase triples, examine every ramp, check
whether each height can continue from an earlier column, search from
every position on the circle and explore both siding moves. They cover
the same exhaustive five-digit inputs and digest checks as the
finite-state benchmarks.

## Words and subsequences

The `zxtext-<operation>-<n>-<salt>` rows use the same 64 words of `n`
three-bit digits and SHA-512 checksum scheme as the finite-state
benchmarks. Digits occupy one byte. Counts wider than one byte use
little-endian order.

- `zxtext_absent` reduces the digits modulo three and finds the shortest
  word over zero, one and two that is not a subsequence. It records the
  lexicographically first such word. A reverse scan keeps the next
  occurrence of each digit and the best choice for each suffix.
- `zxtext_burrows` adds one to each digit and appends a unique zero.
  It ranks the cyclic rotations of this word as packed integers and
  records the last digit of each rotation in rank order. This gives the
  Burrows-Wheeler transform with zero marking the original row.
- `zxtext_dictionary` builds an LZ78 dictionary in a trie. Each new
  phrase gives a pair of bytes, the index of its longest known prefix
  and the next digit. Index zero denotes the empty word. New phrases
  receive consecutive indices starting at one. A final known phrase
  gives its index followed by 255.
- `zxtext_palparts` splits each nonempty prefix into palindromes. It
  records the minimum number of pieces in one byte and the number of
  splits attaining that minimum in 16 bits. It tests each possible
  last piece by comparing its packed digits in both directions.
- `zxtext_subwords` counts distinct subsequences of each length from one
  to `n` in 16 bits each. Appending a digit replaces all subsequences
  ending in that digit with extensions of the shorter subsequences.
  Updating lengths in descending order prevents reuse of the new digit.

Independent Python checks enumerate absent words, sort suffixes, match
whole phrases, split palindromes from the left and collect sets of
subsequences. They compare the result bytes and SHA-512 digests for the
timed rows, eight other salts and all 1,024 five-digit words over zero,
three, five and six. Digest checks use Python and libsodium. Neither is
needed to run the benchmarks.

## Walks on a square grid

Each `zxwalk-<operation>-<n>-<salt>` row reads the same 64 words as the
subsequence benchmarks. Each digit gives a direction in its low two
bits, east, north, west or south in that order. The high bit adds a
second unit step. The walk starts at (32, 32). At most 24 unit steps
keep both coordinates between 8 and 56, so one integer can store a
point as `64 * y + x`. Output points use one byte for x then one for y.

- `zxwalk_dice` rolls a die one quarter turn per step and records the
  new top face in one byte. The top, east and north faces start at one,
  two and three. Opposite faces sum to seven.
- `zxwalk_erasure` erases each loop as soon as it closes. Revisiting a
  point on the surviving path drops all points after it. The result is
  the surviving path in order, including the start.
- `zxwalk_faces` records the number of bounded regions after each step
  in one byte. A new undirected edge creates one region if its endpoint
  was already on the walk. Retracing an edge creates none.
- `zxwalk_rope` moves the first of four knots along the walk. All knots
  begin at the start. After each step, the other knots follow in order.
  If a knot is more than one unit away from its predecessor on either
  axis, it moves one unit toward it on each axis where they differ. The
  result gives the last knot's position after each step.
- `zxwalk_winding` closes the walk by returning to the starting column
  and then the starting row. A scan from right to left counts upward
  crossings minus downward crossings to find each cell's winding number.
  The result gives the sum of positive windings, then the sum of the
  magnitudes of negative windings, each in 16 bits, little-endian.

Independent Python checks rotate all six faces, jump to each point's
last visit, flood the cells between edges, search neighboring positions
for each knot and count crossings of horizontal edges. They cover the
same inputs, result bytes and digest checks as the word benchmarks.

## Positions on a ring

Each `zxwheel-<operation>-<n>-<salt>` row uses the same 64 sequences of
three-bit digits and SHA-512 checksum scheme as the finite-state
benchmarks. The `n` digits occupy positions numbered clockwise from zero.
Fields wider than one byte use little-endian order.

- `zxwheel_balance` starts each position with `n` times its digit in units
  of stock. It equalizes stock with the fewest unit moves between
  neighbors. Clockwise flows equal prefix sums of the initial surpluses
  minus a common offset. The lower median of those sums is the smallest
  offset that minimizes total movement. The result gives each outgoing
  clockwise flow plus 256, then total movement, all in 16 bits. The
  bias covers any flow because a run of k positions has at most
  `7 * k * (n - k)` surplus units, at most 252 for these sizes.
- `zxwheel_draws` removes positions from a doubly linked ring. Starting
  at zero, take one to four steps as given by the low two bits plus
  one. Move clockwise for digits below four and counterclockwise for
  the others. Remove the position reached and resume at its clockwise
  successor. The result lists the removed positions in order, one byte
  each.
- `zxwheel_hubs` places two distinct hubs. Each digit gives the demand
  at its position. Each unit costs its distance along the ring to the
  nearer hub. For each first hub the result gives the minimum total cost
  and the lowest second hub index attaining it, one byte each.
- `zxwheel_phases` reflects position `i` to `(s - i) mod n`. For each
  phase `s` it records the sum of squared differences between original
  and reflected digits in 16 bits. A final byte gives the first phase
  with minimum error. Maximizing the sum of products finds that phase
  because reflection preserves the sum of squares.
- `zxwheel_traffic` treats seven as a wall, other odd digits as cars and
  even digits as gaps. At each of `n` ticks all cars with a gap ahead
  move one position clockwise at once. Each tick records the new car
  positions in a 16-bit mask and the number of moves in one byte.
  Bit zero denotes position zero.

Independent Python checks try starting flows from -252 to 252,
delete from a list, expand outward from both hubs, compare reflected
values directly and update a copy of the road. They compare individual
result lengths, bytes and SHA-512 digests for the timed inputs, eight
other salts, all 4,096 four-digit sequences and all 1,024 five-digit
sequences over zero, three, five and six. Digest checks use Python and
libsodium. Neither is needed to run the benchmarks.

## Packing and load limits

Each `zycargo-<operation>-<n>-<salt>` row adds one to each digit of the
ring benchmarks to give sizes from one to eight. Results use one byte
per field and the same SHA-512 checksum scheme. Prefixes appear in
increasing order of length.

- `zycargo_bins` packs each nonempty prefix into as few bins of capacity
  eight as possible. Items can go in any order. The result gives the bin
  count and the smallest load an optimal packing can leave in its last
  bin. For each subset the program tries every possible last item. One
  byte holds the count in the high four bits and the last load in the
  low four bits, so a single comparison handles both objectives.
- `zycargo_convoy` splits the items in order among one to `n` trucks. For
  each truck count it records the smallest possible maximum load. A
  trial load limit fills each truck with the longest prefix that fits.
  This minimizes the number of trucks needed. The total load is at
  most 96, so seven binary search steps suffice.
- `zycargo_fleet` allows at most two items per boat in any order. For
  each capacity from eight through 16 it records the fewest boats
  needed. The heaviest remaining item travels with the lightest if
  they fit. Otherwise it has to travel alone.
- `zycargo_padding` gives every item on a ring at least one pad. A
  larger item must have more pads than either smaller neighbor. Two
  passes from a smallest item, one in each direction, give the minimum
  number of pads for each item in input order.
- `zycargo_tanks` uses the sizes as wall heights at unit intervals. For
  each prefix of at least two walls the result gives the largest area
  between two walls, their separation times the shorter height. The
  search starts at the ends and drops a shorter wall at each step.
  Keeping that wall and reducing the distance cannot improve the area.

Independent Python references enumerate bin loads, try every cut into
consecutive groups, find maximum matchings, assign pads from smallest
to largest and compare all wall pairs. They check the same inputs,
result lengths, bytes and digests as the ring benchmarks.

## Vehicles and stops

Each `zyfleet-<operation>-<n>-<salt>` row processes 64 sequences of
three-bit digits as in the finite-state benchmarks. Positions start at
zero. Each result field takes one byte. The row starts at one and folds
in every byte of each SHA-512 digest by XOR followed by multiplication
by 1,099,511,628,211 modulo 2^64.

- `zyfleet_boarding` tracks a bus with six seats. Passengers leave
  first. At stop `i`, one to four people then ask to board. The low two
  bits of the digit give their number minus one.
  Their trip takes one stop plus the high bit plus `i mod 3` stops.
  A table of departures tracks occupied seats. Each stop records how
  many board and how many ride on to the next stop.
- `zyfleet_lifts` serves floor requests starting at floor three and
  moving up. It chooses the closest request in its current direction,
  reversing only when none remain that way. Requests on one floor keep
  their input order. Each visit records the request index and cumulative
  distance traveled.
- `zyfleet_parking` parks each arrival on a ring of `n` spaces. Starting
  at the digit modulo `n`, it probes clockwise until it finds a free
  space in the occupancy mask. Each arrival records the assigned space
  and the number of probes, including the successful one.
- `zyfleet_platoons` starts a car at each position with speed one plus
  its digit. Cars cannot pass. A car catching another at or before the
  finish at `n` joins its group. Scanning back from the finish, a car
  leads a new group only if its free arrival time exceeds the latest
  time so far. Cross products avoid rounding. The result lists each
  car's leader in input order, then the number of groups.
- `zyfleet_reserves` finds the least fuel needed to complete one lap
  from each station on a ring. A station supplies its digit in fuel
  before the next leg costs three units. A forward pass records the
  worst deficit before each station. A backward pass covers the rest
  of the route and accounts for fuel carried across station zero.

Independent Python checks track individual riders, sort requests by
floor, remove free spaces from a list, compare exact arrival fractions
and test every prefix of each lap. They compare result lengths, bytes
and SHA-512 digests for the timed rows, eight alternate rows, all 4,096
four-digit sequences and all 1,024 five-digit sequences over zero,
three, five and six. Digest checks use Python and libsodium. Neither is
needed to run the benchmarks.

## Rankings and voting weights

Each `zypolls-<operation>-<n>-<salt>` row uses the same inputs and
SHA-512 checksum scheme as the vehicle benchmarks. Indices start at
zero. Result fields take one byte unless noted otherwise.

- `zypolls_consensus` minimizes pairwise disagreements with the ballots
  for four candidates. Each digit ranks its value modulo four
  first. The order then advances cyclically for digits below four and
  retreats for the rest. For each subset, try each possible first
  candidate. Start with the best score for the remaining subset. For
  each remaining candidate, add one for each ballot that ranks that
  candidate ahead of the proposed first candidate. The result
  gives the lexicographically first optimal order and the total number
  of disagreements, at most six per ballot.
- `zypolls_council` distributes `2n + 1` seats among parties. Each
  party has one vote plus its digit. Each seat goes to the party with
  the largest `votes / (2 * seats + 1)` at that point. Comparing
  cross products gives exact ties, which favor lower indices. The result
  records the winning party for each seat in succession.
- `zypolls_districts` divides a row of precincts into groups of two or
  three. Each precinct has seven voters, with its digit voting red.
  A district needs a strict red majority to count as a win. For every
  prefix of length at least two, the result gives the most districts
  red can win and the number of partitions attaining that maximum.
  Trying each last district extends only complete partitions.
- `zypolls_pairing` assigns each of `n` applicants to one of `n` seats.
  Applicant `i` lists seats in cyclic order starting at digit `i` modulo
  `n`. Seat `j` ranks applicants cyclically starting at `j` plus digit
  `j` modulo `n`. Each seat keeps the better offer. A rejected applicant
  tries the next choice, so there are at most `n * n` proposals.
  The result lists the eventual occupants in seat order.
- `zypolls_swings` gives each voter one plus its digit in votes. For each
  voter it counts losing coalitions that would reach a strict majority
  by adding that voter. A table counts subsets by weight. To exclude
  a voter of weight `w`, subtract the count already computed without
  that voter at weight `s - w` from the full count at `s`. Each result
  is a little-endian 16-bit count, at most 2,048.

Independent Python checks try all 24 candidate orders, sort all possible
seat quotients, enumerate partitions, resolve proposals in parallel
rounds and enumerate coalitions without each voter. The matching check
also rules out any applicant and seat that prefer each other to their
assigned partners. Input coverage and digest checks match the vehicle
benchmarks. Both families also cover every sequence of three or five
digits and all 4,096 sequences of twelve digits drawn from zero and
seven.

## Mirrors, clocks and motion

Each `zyrig-<operation>-<n>-<salt>` row uses the vehicle benchmarks'
64 sequences of three-bit digits and SHA-512 checksum scheme. Positions
start at zero. Result fields take one byte unless noted otherwise.

- `zyrig_beams` places three mirrors in each column. Read the digit
  from its low bit at the top: one means `/`, zero means `\`. A ray
  enters each column from above. Each result gives its exit side
  (east, south, west or north as 0 through 3), row or column along
  that side and number of cells visited. Reflection is reversible, so
  a ray from outside cannot revisit a cell in the same direction.
  The three rows and four directions bound the visit count by `12n`.
- `zyrig_clocks` flashes clock `i` whenever `time + i` is divisible by
  its digit plus two. For each prefix the result gives the first
  nonnegative time all clocks flash together and the gap between such
  times, both little-endian 16-bit integers. If they never coincide,
  the pair is 65,535 and zero. Each new period is at most nine, so
  nine successive times on the old schedule cover all possible phases.
- `zyrig_impacts` sends equally spaced particles at the same speed
  right for digits below four and left otherwise. Strength starts at
  one plus the low two bits. On collision the stronger loses one and
  the weaker disappears. Ties destroy both. A stack holds rightward
  particles until they meet a leftward one. The result lists final
  strengths in input order, with zero for missing particles.
- `zyrig_jumps` starts at rest one place before the first pad. Before
  each forward jump, speed may change by at most one. It must stay
  positive and gives the jump length. Each landing pad limits speed
  to one plus its digit modulo four. A table indexed by pad and speed
  tracks shortest paths. Each pad records the fewest jumps to reach it
  and the number of shortest paths as a little-endian 16-bit count.
- `zyrig_piles` starts each pile with its digit in grains. A toppling
  sends one grain to each neighbor, losing grains beyond the ends.
  Left-to-right sweeps topple each pile as many times as it can afford.
  Giving each grain at `i` weight `(i + 1) * (n - i)` makes the total
  fall by two per toppling. It starts at most at 2,548, so 1,274 sweeps
  suffice. Each pile records its final height and its little-endian
  16-bit toppling count.

Independent Python checks trace direction vectors, intersect flash times
across 2,520 ticks, resolve the earliest collisions, enumerate jump paths
and topple the tallest pile once at a time. They compare result lengths,
bytes and SHA-512 digests with the same input coverage as the ranking
benchmarks. Digest checks use Python and libsodium.

## Trading and retail

Each `zyshop-<operation>-<n>-<salt>` row uses the same sequences and
checksum scheme as the mirror benchmarks. Result fields take one byte.

- `zyshop_bids` accepts single-unit orders. Digits below four buy and
  the rest sell. The low two bits give the limit price. A buyer takes
  the cheapest ask at or below its limit. A seller takes the highest
  bid at or above its limit. A queue for each side and price breaks
  ties in arrival order. Each trade records the zero-based index and
  price of the order it took. An order that joins a queue instead
  records 255 twice.
- `zyshop_coupons` prices items at one plus their digit. Paying full
  price earns one coupon on items costing at least five. Spending one
  coupon takes any item for free and earns nothing. Tracking the least
  cash spent for each coupon balance gives two results per prefix:
  minimum spending and the largest balance that attains it.
- `zyshop_labels` replaces prices with the nearest of one to four tags
  chosen from zero through seven. For each tag count it records the
  least total absolute change. Each tag serves a contiguous interval
  of prices. For one interval, choosing a median moves only the smaller
  population across each gap between successive prices. Summing these
  counts gives the interval cost. Trying each last interval finds the
  best split for each prefix of the eight price levels.
- `zyshop_racks` reads requests for eight items. A missing item must
  load onto the rack, displacing another if the rack is full. A reverse
  scan finds the next request for each item. Evicting the one needed
  farthest in the future minimizes loads. Items never needed again come
  first for eviction. For each capacity from one to four the result
  records cumulative loads after every request, starting with an empty
  rack.
- `zyshop_stamps` supplies unlimited stamps of each digit plus one.
  For amounts from one to 64 it tries each last stamp to find the
  fewest stamps needed, capping the count at nine. For each budget of
  one through eight stamps the result gives the length of the unbroken
  range starting at one and the total number of distinct positive
  amounts reachable within budget.

Independent Python checks search a list of open orders, keep all
reachable spending and coupon pairs, enumerate tag sets, try every
choice of rack eviction and extend sets of reachable postage amounts.
Input coverage and digest checks match the mirror benchmarks.

## Table games

Each `zytable-<operation>-<n>-<salt>` row uses the vehicle benchmarks'
64 sequences of three-bit digits and SHA-512 checksum scheme. Positions
start at zero. Result fields take one byte unless noted otherwise.

- `zytable_bowling` scores seven-pin frames. Each roll knocks down as
  many pins as its digit allows, up to the number still standing. A
  strike ends the frame after one roll and scores the next two rolls
  again. Clearing the pins on the second roll scores the next roll
  again. The result gives the running score after each roll, counting
  only pins already knocked down.
- `zytable_boxes` draws the twelve sides of a two-by-two grid of boxes.
  Horizontal edges come first, then vertical edges, each in row order.
  Each digit modulo the number of undrawn edges selects one of them in
  that order. A player who completes a box keeps the turn. Each move
  records the edge and both players' cumulative box masks. The first
  player uses the low four bits, with box numbers in row order.
- `zytable_drops` alternates players on a four-by-four board. The low
  two bits choose a column. A disc falls to the lowest free cell. A
  full column costs a turn. The result records the cell in row order
  from the bottom, or 255 for a full column, and a mask of new lines
  of four. From low to high the bits mean horizontal, vertical, rising
  left and rising right. A guard bit between rows prevents wrapping.
- `zytable_mancala` starts with three seeds in each of three pits per
  player. Stores at positions three and seven start empty. Each digit
  modulo three selects a pit on the current side. Sow its seeds in
  increasing circular order, skipping the other store. Landing in the
  player's store earns another turn. Landing in an empty pit on that
  side captures the last seed and the opposite seeds if any are there.
  Choosing an empty pit passes. Each turn records the landing position
  or 255 for a pass, then both stores. The final eight counts follow.
- `zytable_matches` compares every three-digit window with the first.
  It records exact matches and matches in the wrong position. Sliding
  frequency counts track the total overlap without reusing any digit.
- `zytable_melds` groups tiles into equal triples or runs of three
  consecutive ranks. Each prefix records the most disjoint groups and
  the largest number of triples at that optimum. Three runs starting
  at one rank can become three triples. Tracking zero to two starts
  at each of the previous two ranks therefore suffices.
- `zytable_slides` moves nonzero tiles left. Equal adjacent ranks merge
  into the next rank, scanning from the left without merging a new tile
  again. The result gives all `n` ranks with zeros on the right, then
  the sum of two to the power of each merged rank in 16 little-endian
  bits.

Independent Python checks rescore completed frames, track undrawn
edges and occupied cells, follow each player's sowing path, remove
matches, search disjoint groups and pair compacted tiles. They compare
lengths, result bytes and SHA-512 digests on both tiers for the timed
rows, alternate salts, all octal sequences of lengths three through
five and all length-twelve sequences over zero and seven. Digest checks
use both hashlib and libsodium.

## Processor and interconnect traces

Each `zytrace-<operation>-<n>-<salt>` row uses the table games' digit
sequences and checksum scheme. These are deterministic models, not
measurements of the host processor. Indices and cycles start at zero.
Each result field takes one byte.

- `zytrace_banks` sends all reads together to two memory banks, one
  for even addresses and one for odd. Each bank broadcasts one address
  per cycle in order of first request. Each lane records the service
  cycle and the index of the first lane to request its address.
- `zytrace_branches` predicts four branches with separate two-bit
  histories and four shared saturating counters. The low input bit is
  the outcome and the upper two identify the branch. XOR of the branch
  and its history selects the counter. Histories start at zero, newest
  bit low. Counters start at one and predict taken at two or three.
  Each event records the counter index, prediction and updated count.
- `zytrace_coherence` follows one cache line across four cores. The low
  bits select the core and the high bit requests a write. The first
  result byte gives the bus action: no request, read, read for ownership
  or upgrade as zero through three. Bit two flags a writeback from a
  different core. The second byte packs two bits per core, core zero
  first in the low bits. Invalid, shared, exclusive and modified are
  zero through three. All cores start invalid.
- `zytrace_fabric` routes batches of up to eight packets. Input port `i`
  starts on wire `i`. Each stage replaces the next wire bit with the
  corresponding destination bit, low bit first. The lowest input port
  wins a conflict. A dropped packet keeps its earlier reservations. Each
  packet records the first blocked stage and wire, or stage three and
  the destination on success.
- `zytrace_forwarding` reads two bytes at the address in the low two
  bits. If the high bit is set, event `i` then writes `2i + 1` and
  `2i + 2` there. Memory starts at zero. A store commits three events
  later, before the read. Each byte uses the youngest overlapping store
  still pending, if any. The result records both bytes and a two-bit
  mask of forwarded bytes, low address first.
- `zytrace_renames` dispatches two instructions per cycle. The low two
  bits select destination `d`. A fast instruction reads registers `d + 1`
  and `d` and takes one cycle. A set high bit selects a three-cycle
  instruction reading `d + 1` and `d + 2`. Register numbers wrap at four.
  Execution starts when both sources are ready. Up to two instructions
  retire in order per cycle. Each result gives the last writer of each
  source (one-based, zero for the initial value), then the start, finish
  and retirement cycles.

Independent Python checks group requests by bank, keep branch histories,
track a set of cache readers, resolve conflicts stage by stage, timestamp
memory bytes and search backward for register producers. Input coverage,
framing and digest checks match the table games.

## Bytecode analysis and lowering

Each `zyvm-<operation>-<n>-<salt>` row uses the table games' 64 sequences
of three-bit digits and SHA-512 checksum scheme. Indices start at zero.
Position `n` denotes the exit. Each result field occupies one byte.

- `zyvm_depths` uses the low two bits as the number of operands to pop
  and the high bit as the number to push. Each prefix records the least
  starting depth that avoids underflow, the resulting depth, the peak
  depth and the first instruction count at that peak. A deeper starting
  stack raises all earlier depths by the same amount.
- `zyvm_jumps` lays out variable-length instructions. Digits below four
  take one byte plus the digit. The other digits branch from instruction
  `i` to `(i + 2 + 2 * (digit - 4)) mod (n + 1)`. A branch grows from
  one byte to three if the displacement from its end falls outside
  −4 through 3. Growth cannot bring a branch back into range. Each
  instruction records its final byte offset, size and displacement plus
  64. The last field is zero for nonbranches.
- `zyvm_liveness` computes live registers on entry to each instruction.
  The low two bits select register `r`. A clear high bit assigns the next
  register's value to `r`, wrapping at four. A set high bit reads `r` and
  can jump to `(i + r + 2) mod (n + 1)` or fall through. The exit reads
  register zero. A backward scan adds bits until no mask changes.
- `zyvm_merges` finds the first later position every path must visit.
  Each instruction either falls through or skips as many instructions
  as its digit specifies, stopping at the exit. Walking the two
  successors' chains of known merges finds their first common position.
- `zyvm_moves` implements simultaneous copies. Register `i` takes the
  original value of `(i + 1 + digit) mod n`. The smallest pending
  destination whose old value is no longer needed goes first. When only
  cycles remain, the smallest pending destination saves its old value
  in register `n`. The result gives the move count, then source and
  destination for each move. Self-copies need no moves.
- `zyvm_postfix` treats the digits as the precedences of left-associative
  binary operators between `n + 1` operands. Higher precedence binds
  first. A leaf needs one register. A binary operation can reuse either
  input register. Each operator in postfix order records its input
  position, minimum register count and a bit indicating that evaluating
  the right subtree first saves a register. Ties favor the left.

Independent Python checks use cumulative stack balances, widen one
branch at a time, search for reads before writes, intersect sets of
unavoidable positions, replay copies and split expressions recursively.
They compare individually length-prefixed results and SHA-512 digests
on both tiers for the timed rows, alternate salts, all octal sequences
of lengths three through six, every length-twelve sequence over zero
and seven, and 4,096 mixed length-twelve inputs. Both hashlib and
libsodium check the digests.

## Signal measurement and reconstruction

Each `zywave-<operation>-<n>-<salt>` row treats the 64 sequences from
bytecode analysis as signals with `n` samples each. Levels run from zero
to seven. Positions start at zero. Except for the correlation sums,
each output field takes one byte.

- `zywave_compress` starts at level three with step one. It steps up if
  the sample meets or exceeds the estimate and down otherwise, clipping
  to the allowed levels. After the first move, a repeated direction
  doubles the step and a reversal halves it, within one through four.
  Each sample records an up bit, the new estimate, absolute error and
  next step.
- `zywave_crossings` starts a pulse at the first sample of at least five.
  The pulse ends just before the next sample of at most two or at the
  end of the signal. The result gives the count, then each pulse's start,
  width, first peak position and sum of levels.
- `zywave_energy` computes autocorrelation for lags zero through `n - 1`.
  Each little-endian 16-bit sum includes one product for every pair of
  samples that far apart. Lag zero gives the sum of squares.
- `zywave_median` tracks a five-sample window in eight frequency bins.
  Each position records the middle value by rank. At either end the
  window reflects the signal without repeating the endpoint.
- `zywave_resample` gives each sample a width of seven and redistributes
  the signal over seven bins of width `n`. Each bin records its area
  (level times overlap, summed over samples) and mean level rounded to
  the nearest integer, with ties rounding up.
- `zywave_smooth` minimizes the sum of squared errors plus three times
  the sum of absolute changes in reconstructed level. Two passes over
  the levels propagate the cost of changing level in either direction.
  Each prefix records the minimum cost and the lowest final level that
  attains it.

The independent Python checks track step exponents, group threshold
crossings, multiply packed coefficients, sort reflected windows, repeat
samples at unit width and compare every pair of successive levels.
Input coverage, result framing and SHA-512 checks match the bytecode
benchmarks.

## Three-row binary images

Each `zzatlas-<operation>-<n>-<salt>` row processes the 64 sequences
from the table games. A digit describes one column of three pixels.
Bit zero is at the top. A set bit marks a filled pixel. Columns and
rows start at zero. Pixels beyond the image are empty. Each operation
folds the SHA-512 digest of each result into the row checksum. All
result fields occupy one byte.

- `zzatlas_blur` applies weights 1, 2 and 1 along each axis. Separate
  byte lanes keep the three vertical sums apart during the horizontal
  pass. The result gives the unscaled sums from 0 to 16 in column order,
  top to bottom within each column.
- `zzatlas_closing` spreads every filled pixel to its four edge
  neighbors. A pixel survives if this expanded image covers it and all
  four neighbors. Keeping a one-pixel margin during expansion preserves
  the original border pixels. The result gives the surviving column
  masks, including any gaps filled by the operation.
- `zzatlas_corners` visits each vertical grid line, including the two
  outer edges. Its three counts classify vertices with one, three or
  two diagonally opposite filled neighbors. Straight edges do not count.
- `zzatlas_life` advances four generations. A pixel with three filled
  neighbors becomes or stays filled. With two it keeps its state.
  Otherwise it clears. Only the eight surrounding positions count.
  Each generation records its new column masks from left to right.
- `zzatlas_mirrors` measures asymmetry about each vertical axis through
  a column or halfway between columns, from left to right. It subtracts
  the number of reflected matches from the filled area. The result
  counts filled pixels whose reflections are empty or outside the image.
- `zzatlas_squares` records the side of the largest filled square ending
  at each pixel as its bottom right corner, in the same order as the
  blur sums. At a filled pixel, extend the smallest of the three squares
  ending above, to the left and diagonally above left.

Independent Python models use direct neighborhood sums, sets of covered
positions, lists of adjacent cells, explicit neighbor counts, reversed
bit strings and square enumeration. They compare each length-prefixed
result and its SHA-512 digest on both tiers for the timed rows, alternate
salts, all octal inputs of lengths three through six, all length-twelve
inputs over zero and seven, and 4,096 other length-twelve samples. Both
hashlib and libsodium check the digests.

## Short sequence encodings

Each `zzcodec-<operation>-<n>-<salt>` row uses the binary image
benchmarks' 64 sequences as strings of octal digits. Each encoding
contributes one SHA-512 digest to the checksum. The two bit streams
start with a one-byte bit count, followed by the bits in order from
the high bit of the first byte. Unused low bits are zero.

- `zzcodec_arithmetic` subdivides an interval of width `16^n` starting
  at zero. In digit order the eight subintervals take 1, 1, 2, 4, 4,
  2, 1 and 1 sixteenths of the current width. No rounding is necessary.
  The final lower endpoint and width each occupy six little-endian bytes.
- `zzcodec_gamma` adds one to each digit. For a value with a binary
  representation of length `b`, emit `b - 1` zero bits and then all
  `b` bits of the value.
- `zzcodec_packets` finds the shortest packet stream by computing the
  best byte count for each suffix. A literal packet holds a count from
  one to four followed by that many digits, one per byte. A run packet
  holds 128 plus the repeat count and one digit. Runs require at least
  two copies. When several first packets yield the same total length,
  take the one that consumes the most digits.
- `zzcodec_ranks` counts the distinct permutations of the input and
  finds the input's zero-based lexicographic rank among them. Each
  result is a little-endian 32-bit integer. The share of permutations
  starting with a smaller digit equals the fraction of remaining
  digits smaller than the current one.
- `zzcodec_rice` encodes changes from the preceding digit, initially
  zero. Map nonnegative changes to twice their value and negative ones
  to twice their magnitude minus one. The preceding mapped value starts
  at zero. It selects `k` equal to zero below three, one from three
  through six and two otherwise. For a mapped value `v`, emit one zero
  bit per whole `2^k` in `v`, a one bit and the low `k` bits of `v`.
- `zzcodec_trits` reads the digits as one unsigned octal integer,
  most significant digit first. It emits balanced ternary digits in
  the opposite order, one byte each. Remainder two represents minus
  one and carries one into the next position. Zero takes one byte.

Independent Python models build intervals from the last digit backward,
concatenate bit strings, compare packet choices recursively, count
permutations with factorials and normalize ordinary ternary digits.
Input coverage, result framing and digest checks match the binary
image benchmarks.

## Exact distributions from fair choices

Each `zzdraw-<operation>-<n>-<salt>` row uses the 64 digit sequences
from the table games. Each digit gives a choice between two equally
likely actions. Each operation counts outcomes over all `2^n` sequences
of choices. Each result is a histogram of little-endian 16-bit counts.
The program checks their sum and folds the SHA-512 digest of the
histogram into the row checksum.

- `zzdraw_barriers` starts a walk at four. Move left or right by one
  plus the digit modulo three. A walk that reaches or passes zero or
  eight stops at that boundary. Both choices at each remaining step
  keep it there. The bins give final positions from zero through eight.
- `zzdraw_maxima` keeps or skips each digit. The first bin counts the
  empty selection. The others count selections by maximum from zero
  through seven. Each occurrence of a digit doubles the number of ways
  to select values up to that digit. Subtract the previous cumulative
  count to find the number with that exact maximum.
- `zzdraw_pairs` keeps or skips each digit and looks for two consecutive
  kept digits of the same parity. Each input position gets a count of
  the selections where that position ends the first such pair. Track
  selections with no pair by their last parity. A new pair counts once
  for every possible suffix. The last bin counts selections with no pair.
- `zzdraw_residues` adds each digit to a running sum or skips it. The
  bins give the final sum modulo eight in increasing order. Adding a
  digit rotates the counts by its value. Skipping it leaves them in place.

Independent Python models follow both branches of a walk, enumerate
selections, stop at the first pair and multiply polynomials with packed
coefficients. Checks compare each length-prefixed result on both tiers
and verify its SHA-512 digest with hashlib and libsodium. They cover timed
rows, eight alternate length and salt pairs, every octal sequence of
length three through six, every length-twelve sequence over zero and
seven, and 4,096 other length-twelve samples.

## Color rendering

Each `zzink-<operation>-<n>-<salt>` row uses the same inputs and
checksum scheme as the fair choices. A color mask uses bits zero,
one and two for red, green and blue. The first two operations use a
three-digit window at each position for the red, green and blue levels
from zero through seven. The window wraps around the input. Each result
field takes one byte.

- `zzink_diffusion` rounds each channel to off or on and carries its
  rounding error into the next pixel. Start each accumulator at three.
  Add the level, turn the channel on if the sum reaches seven and carry
  the remainder modulo seven. The output gives one mask per pixel.
- `zzink_hues` records hue, saturation and value per pixel. Hue starts at
  red and advances by 42 at each of yellow, green, cyan, blue and magenta
  before wrapping at 252. Interpolate linearly as the middle channel
  rises from the minimum to the maximum or falls back in alternate
  intervals. Value is 36 times the maximum.
  Saturation is 252 times the range divided by the maximum. Round down.
  Gray pixels, including black, have zero hue and saturation.
- `zzink_layers` blends each digit as a half-opaque color mask over the
  previous result, starting from black. Twelve fractional bits keep all
  twelve blends exact. After each layer record the three channels in RGB
  order, scaled to 255 and rounded to the nearest integer with ties up.
- `zzink_palette` selects three of the eight masks to represent the
  input masks with the least total error. A differing red, green or blue
  bit costs two, four or one. The result starts with a palette bitmap
  whose set bits identify its members. The total error and the nearest
  palette mask for each digit follow. Ties favor smaller bitmaps and
  then smaller masks.

Independent Python checks round cumulative levels, interpolate on six
color intervals, sum layer contributions and score every palette using
precomputed nearest colors. Input coverage, result framing and digest
checks match the fair choices.

## Keyboard input

Each `zzkeys-<operation>-<n>-<salt>` row uses the same inputs and
checksum scheme as the fair choices. Keys start released. Bit zero
represents key zero in every mask. Result fields take one byte each.

- `zzkeys_debounce` reads a three-key mask per tick. Each key has a
  counter that starts at zero, rises by one while pressed and falls by
  one while released. At three the key reports pressed. At zero it
  reports released. Counters stop at these limits. Two bit planes update
  all three counters together. Each tick records the reported mask.
- `zzkeys_ghosts` toggles the switch named by each digit in a two-row,
  four-column matrix numbered in row order. Each closed switch connects
  a row to a column. When the rows share a column, both rows see every
  column connected to either one. Record a mask of switches that appear
  closed but are open after each toggle.
- `zzkeys_layouts` assigns keys zero through three to positions zero
  through three in a line. A finger starts at the shift key in position
  four. Visit the key named by the low two bits of each digit. If the
  high bit is set, visit shift immediately before that key. The result
  gives the minimum total distance, the number of optimal layouts and
  the lexicographically first optimal list of positions in key order.
- `zzkeys_repeat` reads a three-key mask per tick and records a mask of
  new presses and repeats. The most recently pressed key still down
  controls repeats. Ties favor the lowest key. Whenever control changes,
  wait three ticks for the first repeat, then repeat every two ticks.

Independent Python checks use separate counters, search the switch
connections, weight distances by transition counts and scan back through
held keys. Input coverage, result framing and digest checks match the
fair choices.

## Weaving patterns

Each `zzloom-<operation>-<n>-<salt>` row uses the same inputs and
checksum scheme as the fair choices. A digit describes one row across
three lengthwise threads (the warp). Bit zero names thread zero.
Rows and threads start at zero. Fields take one byte unless noted.

- `zzloom_floats` treats set bits as raised threads. For each thread,
  record its longest raised run and longest lowered run. Runs can cross
  the end of the pattern but cannot exceed its length.
- `zzloom_shafts` groups threads that always move together or always
  move in opposite directions. After each row, record each thread's
  lowest numbered group member. Add four if the two move in opposite
  directions. Once threads differ in how they change relative to the
  first row, they stay in separate groups.
- `zzloom_stripes` treats set bits as requests for white rather than
  black. The warp shows where row and thread numbers have equal parity.
  One crosswise thread (the weft) shows elsewhere in each row. Choose
  colors to minimize mismatches plus weft color changes. Record the
  cost, the white warp mask and a 16-bit little-endian weft mask with
  row zero at bit `n - 1`. Ties favor the smaller masks. The low 12 bits
  of each running score hold the weft mask to resolve ties by comparison.
- `zzloom_treadles` assigns a distinct nonempty lift mask to each pedal.
  A row can use any combination of pedals. It is possible if the union
  of all lifts contained in that row equals the row. Record the fewest
  pedals needed for the pattern, the number of optimal sets and the
  smallest set mask. Bit `m - 1` selects lift mask `m`.

Independent Python checks split repeated bit strings, compare complete
thread histories, enumerate weft masks and build all pedal unions.
Input coverage, result framing and digest checks match the fair choices.

## Train schedules and fares

Each `zzrail-<operation>-<n>-<salt>` row uses the same inputs and
checksum scheme as the fair choices. Positions start at zero. Each
position contributes the following bytes in input order.

- `zzrail_braking` gives the greatest possible speed at each marker.
  The speed limit is one plus the digit. The train starts at rest one
  marker before the first and stops one marker after the last. Speed
  can rise by two or fall by one per marker. A forward pass limits
  acceleration. A backward pass leaves enough room to brake.
- `zzrail_fares` gives the lowest cost to cover all days from this day
  onward, then the number of optimal plans as a little-endian 16-bit
  count. Buy a ticket on the first uncovered day. A single day costs
  one plus its digit. Three days cost ten and six days cost sixteen.
  A pass can extend past the last day.
- `zzrail_transfers` gives the latest departure on each leg and the
  wait before the next departure or the final deadline at tick 144.
  For digit `d`, trains depart every `d + 2` ticks from tick zero. Travel
  takes `1 + (d mod 3)` ticks. An arrival can connect
  to a departure at the same tick.
- `zzrail_tunnel` gives each train's earliest entry and exit ticks.
  Train `i` arrives at tick `2i`. The high bit gives the direction and
  the low two bits add to a crossing time of two ticks. Entry and exit
  each follow strict arrival order. Two trains can share the tunnel in
  one direction. An exit frees a place immediately, but the opposite
  direction must wait two ticks after the last exit.

Independent Python checks apply each marker's limit at every position,
enumerate ticket plans, search start times using forward connections
and try tunnel entries one tick at a time. Input coverage, result
framing and digest checks match the fair choices.

## Fitting survey readings

Each `zzsurvey-<operation>-<n>-<salt>` row treats the digits from the
fair choices as equally spaced readings. Except for slopes, each field
takes one byte. Medians use the lower middle value for even counts.

- `zzsurvey_bins` splits readings at or below a threshold from those
  above it. Choose the integer threshold that minimizes the sum of
  squared deviations from the two group means. Both groups must be
  nonempty. The benchmark compares the variation between groups using
  integer products. Record the smallest optimal threshold, the number
  of optimal thresholds, then each group's count and sum, low group
  first. Equal readings give threshold 255, zero ties and one low group
  followed by two zeros.
- `zzsurvey_levels` fits a nondecreasing sequence by least squares.
  Start a block at each reading and merge adjacent blocks whenever
  their means are out of order or equal. Record each final block's sum
  and length in sequence order. Their ratio gives the fitted level.
- `zzsurvey_periods` fits a repeating pattern. Try each period `k` that
  fits at least twice. Use all readings, including the last partial
  cycle. Each phase takes the lowest level minimizing its absolute
  error. The score adds `2 * (k - 1)` to the sum of absolute errors.
  Record the best score, shortest optimal period, number of optimal
  periods and the fitted levels for that shortest period.
- `zzsurvey_slopes` takes slopes between every pair of readings one
  or more positions apart. Record the median slope plus seven and the
  median absolute deviation from the median slope. Multiply both by
  27,720 and store each as a little-endian 32-bit integer. All possible
  separations divide this scale, so the rank searches need no rounding.

Independent Python checks minimize squared error directly, repeatedly
choose the longest prefix with minimum mean, sort readings by phase
and take medians of exact scaled slopes. Input coverage, result framing
and digest checks match the fair choices.

## Search trees and heap order

Each `zztree-<operation>-<n>-<salt>` row uses the 64 digit sequences
from the table games. Positions start at zero. Unless noted otherwise,
each result field occupies one byte.

- `zztree_heaps` builds a ternary max heap from the last parent up.
  Larger digits come first, with ties going to earlier positions. A
  deletion replaces the root with the last entry and sifts it down.
  Record the original positions in level order after construction and
  after every deletion. The result contains `n * (n + 1) / 2` bytes.
- `zztree_hot` searches an initially empty binary search tree for each
  digit. Split the search path into smaller and larger keys and make the
  requested key the new root, inserting it if absent. Record the number
  of keys inspected on each search, then the final root, eight left
  children and eight right children in key order. Key references use the
  digit plus one, with zero for an empty link or absent parent.
- `zztree_optima` finds the cheapest binary search tree for every nonempty
  prefix. Position `i` has search weight one plus digit `i`. A comparison
  costs the weight of the requested key, including at the root. Try each
  root of each contiguous interval and combine optimal child trees. For
  each prefix write the minimum cost in two bytes, the smallest optimal
  root position and the number of optimal trees in four bytes. Both
  multibyte fields use little-endian order.
- `zztree_splits` inserts `16 * digit + position` into a 2-3-4 tree. Split
  full nodes on descent, retaining the left part and promoting the
  middle key. Allocate a new root before its right child when splitting
  the root. Record the final root number, then each node in allocation
  order as a count, three key slots and four child numbers. Nodes start
  at one. Unused slots and missing children contain zero.

Independent Python checks use recursive sifting, rebuild the search tree
by most recent access, memoize subtrees by weight sequence and split
child lists before recursive insertion. Input coverage, result framing
and digest checks match the fair choices.

## Line layout and glyph order

Each `zztype-<operation>-<n>-<salt>` row uses the same inputs and
checksum scheme as the fair choices. Positions start at zero. Fields
occupy one byte except for the line break cost. These are small layout
models, not rules for any particular language or font.

- `zztype_breaks` fits words into lines of width 12. Each word has
  width one plus its digit. Adjacent words on a line need one space.
  Minimize the sum of cubed unused widths on all but the last line.
  The last line costs 25 for a single word and zero otherwise. On ties,
  prefer the later break at the first difference. Record the total cost
  in two little-endian bytes, then the cumulative word count after each
  line. The search stores the best first break for each suffix.
- `zztype_forms` joins neighboring glyphs, skipping sevens when looking
  for neighbors. A digit in `2..5` joins the next if the next is one or
  in `3..5`. Record four times the digit plus one for a join to the left
  and two for a join to the right. Combine adjacent four and five into
  a single glyph with base 32 and only the two outer join flags. Sevens
  stay in the output and prevent this combination.
- `zztype_justify` puts all words on one line with the same word widths
  and minimum spaces as the line break model. Add `5 + (W % 11)` spaces,
  where `W` is the sum of word widths. Weight each gap by one plus the
  absolute difference of adjacent widths. Give each gap its proportional
  share rounded down, then give one extra space to each of the largest
  remainders until none remain. Earlier gaps win ties. Record the start
  of every word and the position just past the line.
- `zztype_levels` takes each digit as an embedding level. For thresholds
  seven down to one, reverse each maximal run with levels at or above the
  threshold. Record the original positions in display order. The benchmark
  computes ranks directly. A pair changes order once per threshold up to
  the lowest level between the two positions, including both endpoints.

Independent Python checks optimize prefixes, link consecutive non-seven
positions, sort gap remainders and reverse runs. Input coverage, result
framing and digest checks match the fair choices.

## Weather records

Each `zzweather-<operation>-<n>-<salt>` row uses the digit sequences
and checksum scheme from the fair choices. A digit `d` describes one
day. Each result lists days in input order. Fields wider than one byte
use little-endian order.

- `zzweather_frost` models temperature as `2 * d - 7` degrees at each
  reading, changing linearly between readings. After each interval,
  record the cumulative time below zero in two bytes and twice the
  cumulative area below zero in four bytes. Each interval lasts 840
  ticks. Every nonzero temperature difference divides 840, so a crossing
  falls on a whole tick. The area uses degrees times ticks.
- `zzweather_haze` assigns a weight to every sequence of clear or hazy
  days. Multiply a factor of `1 + d` for each clear day and `8 - d` for
  each hazy day, then a factor of three for each adjacent pair in the
  same state. Record the total weight, then the weight of sequences
  with haze on each given day. Each weight occupies eight bytes. Forward
  and backward passes combine the two sides of a day without listing all
  sequences. Divide a day's weight by the total to get its probability
  of haze given all readings.
- `zzweather_melt` adds a snow pile of `2 * (7 - d)` units each day.
  Then every pile loses `1 + (d % 4)` units or all that remains, whichever
  is less. Cumulative melt capacity determines each pile's last day and
  its contribution that day. Record the number of piles left, total melt
  that day and total snow left, one byte each.
- `zzweather_wind` numbers eight compass sectors clockwise from zero.
  For every nonempty prefix, find the shortest clockwise arc containing
  at least three quarters of its readings, including both endpoints.
  Prefer more readings, then the lowest starting sector. Record that
  start, the span in sector steps, the number of readings covered and
  the number of starts tied before the final tie break, one byte each.

Independent Python checks split intervals at exact rational crossings,
force haze on one day at a time, melt individual piles and scan sorted
sectors on a doubled circle. Input coverage, result framing and digest
checks match the fair choices.
