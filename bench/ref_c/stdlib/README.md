# Compare stdlib workloads with GCC

Run from the repository root:

    bench/ref_c/stdlib.sh --check
    bench/ref_c/stdlib.sh --pairs 21

The first command checks 4,673 workloads in both Blade Dev and Release,
without pinning or printing times. The second measures checked Release
against GCC on CPU 5 using `taskset`. Set `CPU` to another allowed CPU
number if needed. Pinning must succeed.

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

The runner builds the [Blade benchmarks](../../std) and the boundary
suites in this directory. Both compilers verify every Blade executable.
For `--check`, each tier runs against the same C binary. The runner
publishes results only if both checksum reports match.
The C driver and kernels compile as C11 at `-O3` without LTO. Separate translation
units keep repeated calls on fixed inputs from collapsing into one operation.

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
| [messages](messages.blade) | ChaCha20 tails, short AEAD records, Ed25519 signatures, X25519 agreement, Noise KK and altered tags |
| [profiles](profiles.blade) | DNS compression depth and label limits, CBOR nesting, map order, 64-bit arguments and rejected tags and indefinite lengths |
| [exchange](exchange.blade) | Chunked and pipelined requests, HTTP/2 settings, continuations and credit, WebSocket fragmentation, control frames and split masks |
| [pressure](pressure.blade) | B+ tree splits and deletes, timer order, ring saturation, partial transfers, slab and map reuse, sequence operations and sorting |
| [elections](elections.blade) | Raft elections, delayed replies, log catch-up, replacement of uncommitted entries and rejection of conflicting commits |
| [numbers](numbers.blade) | Integer parsing, overflow boundaries, formatting, short buffers and round trips |
| [draws](draws.blade) | Seeded generation of integers, byte slices, sorted samples, actions and chunk plans |
| [sequences](sequences.blade) | Sequence searches, predicates, extrema, folds, mapping, filtering and ordering |
| [octets](octets.blade) | Short hex and Base64 inputs, padding errors, UTF-8 scalar boundaries and byte operations |
| [buffers](buffers.blade) | Input refills, delimiter stops, partial output, retained bytes and decimal resumption |
| [fields](fields.blade) | CSV field sizing, quoting, short writes, split reads and malformed fields |
| [paths](paths.blade) | Query spans, percent encoding and decoding, dot segments and path normalization |
| [indices](indices.blade) | Bitmap edits, sorting, first equal keys and inclusive B+ tree ranges with short outputs |
| [dispatch](dispatch.blade) | Partial frame reads and writes, backpressure, retries, half-close, reset and timeout |
| [subnets](subnets.blade) | IPv4 and IPv6 containment, CIDR text round trips, short outputs, prefix replacement and longest matches |
| [queues](queues.blade) | Byte ring skips and lookahead, clock saturation, timer cancellation, reuse and expiry |
| [records](records.blade) | DNS record expansion and re-encoding for A, AAAA, TXT, CNAME and SRV |
| [lzblocks](lzblocks.blade) | LZ77 literal and match limits, short buffers, overlapping copies and malformed blocks |
| [respout](respout.blade) | RESP tree sizes and writes, nested maps and sets, nullable values, signed extremes and short outputs |
| [h2out](h2out.blade) | HTTP/2 prefaces, padding, flow control, priority, push promises, GOAWAY order and extension frames |
| [socketout](socketout.blade) | WebSocket frame writes, split masks, binary continuations, close frames and UTF-8 errors |
| [journals](journals.blade) | Trace queue eviction, wraparound, sequence limits, frame checksums and decoding |
| [branches](branches.blade) | Ordered inserts, split thresholds, deletion, refills, lower bounds and scans after deletion |
| [alarms](alarms.blade) | Interleaved scheduling, clock movement, cancellation, saturation and expiry |
| [names](names.blade) | DNS name expansion and writing, invalid pointers, short buffers and response matching |
| [addresses](addresses.blade) | URI references, IP literals, empty components, invalid authorities, query values and path normalization |
| [prefixes](prefixes.blade) | CIDR syntax and masks, full 256-entry host tables, default routes and longest-prefix matches |
| [markup](markup.blade) | HTML text and attribute escaping, writer errors, retries, nesting and measurement |
| [pages](pages.blade) | Page reservations, FIFO completion bursts and indexed reads across wraparound |
| [atoms](atoms.blade) | S-expression events and errors for every input prefix, including comments, escapes and depth limits |
| [settings](settings.blade) | Typed configuration prefixes, scoped lookup, duplicate keys, numeric limits and storage exhaustion |
| [derivations](derivations.blade) | HKDF-SHA256 extract and expand across padding, block, context and output limits |
| [emission](emission.blade) | JSON array writes, fractional and exponent forms, invalid numbers, escaping and short buffer retries |
| [ports](ports.blade) | Local Mux sends, short frames, exhausted credit, ping, pong, half-close and reset |
| [hostdata](hostdata.blade) | Path terminators, clipped prefix copies, all-or-nothing argument copies and log formatting |
| [cborout](cborout.blade) | Preferred integer widths, byte strings, ASCII text and output retries after short writes |
| [snapshots](snapshots.blade) | Running CRC-32, CRC-32C, Adler-32 and FNV-1a after each of eight updates |
| [probes](probes.blade) | Generated dictionary operations across capacities, key strides and deletion patterns |
| [spans](spans.blade) | Overlapping substring candidates, repeated prefixes and all six ASCII whitespace bytes |
| [readings](readings.blade) | Buffered numeric fields split at every prefix, including empty fields and overflows |
| [partitions](partitions.blade) | Filtering by bit masks, sorting duplicate keys, deduplication and lower bounds |
| [pumps](pumps.blade) | Buffered output through a bounded byte ring with intermittent consumers |
| [replies](replies.blade) | HTTP/1.1 status and reason checks, short writes and decimal and hexadecimal payload sizes |
| [prefaces](prefaces.blade) | HTTP/2 initial SETTINGS frame splits, acknowledgements, payload capacity and parameter limits |
| [csvrows](csvrows.blade) | CSV input prefixes, empty fields, quoted line breaks, malformed endings and short-output retries |
| [respin](respin.blade) | RESP3 pipelines, nested aggregates, nullable values, signed limits and malformed prefixes |
| [vacancies](vacancies.blade) | Slab release strides, duplicate frees, occupancy masks and lowest-free reallocation |
| [rangefills](rangefills.blade) | B-tree deletion, partial refill with shifted keys and asymmetric output limits on inclusive ranges |
| [renewals](renewals.blade) | Full timer queues, stale handles after replacement, early polls and insertion order on deadline ties |
| [pointers](pointers.blade) | DNS suffix expansion across the offset high byte, 16-hop limit and 255-byte name ceiling |
| [backrefs](backrefs.blade) | Consecutive LZ77 matches, overlapping suffixes, two-byte distances and short or malformed blocks |
| [continuations](continuations.blade) | Partial client and server WebSocket writes, interleaved pings and binary message reassembly |
| [scalarwalk](scalarwalk.blade) | UTF-8 scalar probes at every offset and prefix around overlong sequences, surrogate limits and the last code point |
| [recode](recode.blade) | Hex and Base64 digit corruption, discarded bits, length errors and destination clearing |
| [ranks](ranks.blade) | Signed record keys, descending ties and both ends of the equal-key range across the insertion-sort cutoff |
| [refills](refills.blade) | Multiword bitmap release strides, repeated releases, out-of-range bits and refilling the lowest free slot |
| [duplex](duplex.blade) | Bidirectional Mux credit, split frames, half-close and reset from either endpoint |
| [requests](requests.blade) | HTTP/1.1 request writing and segmented reads with fixed-length and chunked bodies |
| [mapkeys](mapkeys.blade) | CBOR map order on split byte-string keys, duplicate keys and width transitions |
| [resends](resends.blade) | Partial echo frames, deferred headers, zero-byte sends, EOF, excessive acknowledgements and reset |
| [drains](drains.blade) | Ring reads interleaved with bursts, lookahead, empty requests and clears |
| [splitcrc](splitcrc.blade) | CRC-32 and CRC-32C over two spans with a gap and intact or damaged trailers |
| [segments](segments.blade) | URI path normalization across encoded dot segments, reserved bytes and capacity limits |
| [intersect](intersect.blade) | Duplicate removal, insertion ranks and intersections of two sorted sequences |
| [overlays](overlays.blade) | IPv6 prefix aliases, host and fallback routes and replacement in full tables |
| [ballots](ballots.blade) | Raft vote persistence, log freshness and election term exhaustion after restart |
| [closings](closings.blade) | Split WebSocket close frames, endpoint-specific codes and malformed reasons |
| [jsoncuts](jsoncuts.blade) | JSON string reads across split escapes, surrogate pairs and invalid hex digits |
| [credits](credits.blade) | Split HTTP/2 window updates, reserved bits, flow control and credit exhaustion |
| [wraptrace](wraptrace.blade) | Trace replay after wraparound, malformed lengths and sequence mismatches |
| [turns](turns.blade) | Full ring rotations, rejected pushes, reverse scans and FIFO order |
| [streamio](streamio.blade) | Memory host read, write and diagnostic faults followed by retries |
| [labelcase](labelcase.blade) | DNS letter case, punctuation, high bytes and truncated question classes |
| [linkports](linkports.blade) | HTML anchors at host and port limits with short writes and escaped queries |
| [debits](debits.blade) | HTTP/2 padded DATA, connection and stream debits and recovery after a stream error |
| [muxfaults](muxfaults.blade) | Mux receive credit, split DATA headers, persistent failures and reinitialization |
| [encpads](encpads.blade) | Base64 and hex output windows one byte short, one byte long and exactly sized |
| [widekeys](widekeys.blade) | Unsigned 64-bit sort and first-match searches near zero and the largest key |
| [treeupdates](treeupdates.blade) | B+ tree overwrites, gap searches and new maximum keys at capacity |
| [deadlines](deadlines.blade) | Clock saturation, backward advances and timer ordering at the last tick |
| [v6format](v6format.blade) | IPv6 zero runs, compressed CIDR spelling, short output windows and prefix parsing |
| [querybytes](querybytes.blade) | Percent-encoded query values, empty keys, split escapes and short destination retries |
| [adlercuts](adlercuts.blade) | Adler-32 checkpoints, empty updates and resumption across word and half-buffer boundaries |
| [keyblocks](keyblocks.blade) | PBKDF2-HMAC-SHA256 with binary inputs, salt padding transitions and partial output blocks |
| [logtails](logtails.blade) | Atomic log appends with used prefixes, invalid tags, short buffers and exact fits |
| [srvwindows](srvwindows.blade) | DNS SRV owner expansion, truncated records, full-width fields and output window retries |
| [pageorder](pageorder.blade) | Timed slab leases, lowest-page reuse and interleaved expirations across generations |
| [nestcuts](nestcuts.blade) | Split JSON literals in nested arrays, mismatched or missing closes and depth overflow |
| [dnsheads](dnsheads.blade) | DNS header reads and rewrites at the 12-byte minimum and the 65,535-byte packet limit |
| [dotquads](dotquads.blade) | Invalid three-byte decimal octets, IPv4 CIDR masking and membership after single-bit edits |
| [slidemoves](slidemoves.blade) | Overlapping byte copies in both directions with short destinations and a 4 KiB snapshot limit |
| [fileviews](fileviews.blade) | Memory file lookups with a final-byte mismatch, a shared zero byte and clipped reads at the path limit |
| [zipweights](zipweights.blade) | Mixed-width dot products on staggered byte windows, split at every prefix and resumed with wrapping sums |
| [objectkeys](objectkeys.blade) | Escaped JSON member names, missing comma and colon capacity, premature object closes and exact retries |
| [argviews](argviews.blade) | Memory argument tables with empty and absent entries, overlapping sources and reused destination windows |
| [clocksteps](clocksteps.blade) | Fake host and virtual clocks at different saturation limits, zero steps and the clock failure sentinel |
| [fusedmaps](fusedmaps.blade) | Fused filtering, squaring and ordered folds from sparse matches to a full slice |
| [hexfields](hexfields.blade) | Optional hexadecimal fields at every prefix with mixed case, invalid bytes, excess width and fallback to the last valid value |
| [utfstrides](utfstrides.blade) | UTF-8 scalar counts across repeated ASCII runs with one- to four-byte separators, partial tails and a damaged final byte |
| [configout](configout.blade) | Configuration rewrites with scoped booleans, padded numbers and quoted strings in short and exact output windows |
| [byteorder](byteorder.blade) | Exact binary differences, embedded zero bytes and prefix and suffix matches after moving a single changed byte |
| [signedcuts](signedcuts.blade) | Signed decimal prefixes at the 19-digit limit, negative zero, invalid signs and short formatting windows |
| [ringrelay](ringrelay.blade) | Two byte rings with different capacities, clipped transfers, partial drains and queued suffixes |
| [sxoffsets](sxoffsets.blade) | S-expression events near the maximum absolute byte offset, including split delimiters and terminal state reuse |
| [intties](intties.blade) | First and last occurrences of signed extrema in sliding windows, including all-equal and two-valued inputs |
| [drawlimits](drawlimits.blade) | Signed samples and unsigned offsets from shrinking intervals at both signed limits and across zero |
| [leasehits](leasehits.blade) | LRU cache hits, full-page eviction and reuse with up to 64 resident keys |
| [activetags](activetags.blade) | Timer expiry and bitmap admission across four hold intervals |
| [timejoins](timejoins.blade) | Nearest timestamps across uneven gaps, midpoint ties and out-of-range queries |
| [ticketmoves](ticketmoves.blade) | Ticket order, inversions and maximum advance under tied deadlines |
| [runpairs](runpairs.blade) | Run-length pairs across byte ring wraparound, partial runs and full capacity |
| [lineitems](lineitems.blade) | Tab-separated quantities and signed prices, credits and invoice totals beyond 32 bits |
| [sweepends](sweepends.blade) | Peak interval overlap, time at the peak, covered ticks and contiguous busy periods |
| [livekeys](livekeys.blade) | Sliding key frequencies, final-copy eviction and peak distinct counts |
| [bytestuff](bytestuff.blade) | Zero-free framing with adjacent zero bytes, trailing empty blocks and 253-byte runs |
| [pathstack](pathstack.blade) | Path normalization with mixed literal and escaped parents, current directories and unreserved bytes |
| [wraplines](wraplines.blade) | Base64 with fixed column limits, partial final lines and one or two padding characters |
| [schedslots](schedslots.blade) | Common meeting starts across two bitmap words, overlapping reservations and the final legal start |
| [beacons](beacons.blade) | Nearest beacons on a square grid, including corner sources and ties at the greatest distance |
| [medians](medians.blade) | Lower medians, tied scores and total absolute deviations across moving windows |
| [frontkeys](frontkeys.blade) | Shared prefixes of sorted binary keys, including duplicate keys and carries across byte boundaries |
| [deltapack](deltapack.blade) | Signed reading changes in one to four bytes, repeated readings and byte ring wraparound |
| [reachsets](reachsets.blade) | Nonempty paths in directed graphs, including repeated edges, isolated vertices and cycles |
| [jobpaths](jobpaths.blade) | Parallel job schedules with shared prerequisites, simultaneous completions and chains of dependent jobs |
| [rimwalk](rimwalk.blade) | Circular elimination with different starting seats and wrapped strides |
| [bagvalues](bagvalues.blade) | Single-use items, capacity limits and ties in the best attainable value |
| [rectcover](rectcover.blade) | Area and perimeter of overlapping rectangles clipped to a grid |
| [skyline](skyline.blade) | Largest rectangle under a skyline with equal bars and tied maxima |
| [minkeys](minkeys.blade) | Least cyclic rotations of binary keys with repeated prefixes |
| [borders](borders.blade) | Matching prefixes and suffixes in periodic and damaged byte strings |
| [rises](rises.blade) | Longest strictly increasing subsequences with repeated values |
| [catchment](catchment.blade) | Water retained by a height profile, including tied spill heights |
| [triads](triads.blade) | Vertex degrees and triangles in undirected graphs |
| [islands](islands.blade) | Connected components in binary grids with four-way adjacency |
| [mirrors](mirrors.blade) | Overlapping palindromes in byte strings, grouped by start |
| [alltokens](alltokens.blade) | Shortest windows containing all required token types |
| [heatwait](heatwait.blade) | Days until the next strictly warmer reading |
| [bracketmap](bracketmap.blade) | Distances between matching parentheses and unmatched positions |
| [squaremap](squaremap.blade) | Upper left corners of all filled squares on a binary grid |
| [paircost](paircost.blade) | Minimum transport distance along a line in each direction |
| [sharedruns](sharedruns.blade) | Longest common runs of bytes and their earliest offsets |
| [hopcount](hopcount.blade) | Fewest forward jumps to each position, including blocked paths |
| [dialgaps](dialgaps.blade) | Clockwise gaps between dial marks, including duplicates and tied maxima |
| [sumspans](sumspans.blade) | Nonempty spans that reach a target sum, including runs of zeros |
| [gridways](gridways.blade) | Path counts for right and down steps around blocked cells |
| [ringlife](ringlife.blade) | Cell states and populations under four rules on a circular grid |
| [movefront](movefront.blade) | Move-to-front ranks and final symbol order after repeated accesses |
| [zigrows](zigrows.blade) | Zigzag byte reordering with incomplete final cycles |
| [teamgap](teamgap.blade) | Smallest score range for a team of a given size, including ties |
| [linecover](linecover.blade) | Fewest fixed-width intervals covering requested sites in each prefix |
| [pricebars](pricebars.blade) | Consecutive days with prices at or below the current price |
| [boxblurs](boxblurs.blade) | Square averages clipped to image edges and a mask of bright pixels |
| [quadloops](quadloops.blade) | Undirected four-cycles through each vertex, including cycles with chords |
| [commonseq](commonseq.blade) | Longest common subsequence lengths as the first string grows |
| [swappairs](swappairs.blade) | Strict inversions contributed by each key and the total number of adjacent swaps |
| [spinloads](spinloads.blade) | Cyclic window sums, the first maximum and ties, including windows longer than a lap |
| [editrows](editrows.blade) | Unit edit distances to a target string and its closest prefix |
| [shoremap](shoremap.blade) | Coastline exposed to open water, excluding the shores of lakes |
| [palparts](palparts.blade) | Fewest palindromes forming each prefix and the number of optimal partitions |
| [ropejoins](ropejoins.blade) | Shortest pairs of ropes joined at each step and the total length processed |
| [nextkeys](nextkeys.blade) | Lexicographic successors of byte keys with repeated symbols and wraparound |
| [majorities](majorities.blade) | Strict majority votes for every prefix, including ties and changes of winner |
| [fuelstarts](fuelstarts.blade) | Minimum starting fuel for each rotation of a circular trip |
| [lightmap](lightmap.blade) | Horizontal and vertical lamp coverage on square grids with walls |
| [codeways](codeways.blade) | Ways to split decimal prefixes into codes from 1 to 26 without leading zeros |
| [wirecost](wirecost.blade) | Minimum wiring cost between points at Manhattan distances, including coincident points |
| [coinmiss](coinmiss.blade) | Smallest positive sum missing from the subsets of a bag of coins |
| [elbows](elbows.blade) | Right angles formed by marked cells in a row and column |
| [toleruns](toleruns.blade) | Longest run of good samples within a repair budget |
| [seamcost](seamcost.blade) | Cheapest paths from the top row of a grid to each bottom cell |
| [ringpicks](ringpicks.blade) | Maximum reward for nonadjacent seats around a ring with one required gap |
| [orbitlens](orbitlens.blade) | Tail lengths, periods and cycle entries in a graph with one successor per vertex |
| [boatloads](boatloads.blade) | Fewest two-seat boats for passengers under a weight limit |
| [bookslots](bookslots.blade) | Best reward by deadline for nonoverlapping bookings |
| [tileways](tileways.blade) | Domino tilings of each prefix of a two-row strip with blocked cells |
| [wildhits](wildhits.blade) | Overlapping matches of patterns with single-symbol wildcards |
| [stockfees](stockfees.blade) | Best realized profit after each price with a fee per sale |
| [onebreak](onebreak.blade) | Fewest bit flips to put zeros before ones and the number of optimal splits |
| [turnruns](turnruns.blade) | Longest subsequence with alternating strict rises and falls in each prefix |
| [triswap](triswap.blade) | Fewest swaps of arbitrary positions needed to sort three colors |
| [burstlast](burstlast.blade) | Maximum score for removing a sequence and all optimal last positions |
| [cutnodes](cutnodes.blade) | Vertices whose removal increases the number of connected components |
| [freshspan](freshspan.blade) | Longest suffix without repeated symbols in each prefix |
| [shortjobs](shortjobs.blade) | Completion order and waiting time under shortest-job-first scheduling |
| [townhall](townhall.blade) | Minimum total walking distance and all optimal meeting sites |
| [rectpins](rectpins.blade) | Axis-aligned rectangles and squares with marked corners, grouped by height |
| [queenview](queenview.blade) | Visible neighbors of each queen along rows, columns and diagonals |
| [rowcover](rowcover.blade) | Fewest rows and columns covering all marks in each prefix of rows |
| [hillpaths](hillpaths.blade) | Length and multiplicity of the longest climbs from each grid cell |
| [drybasins](drybasins.blade) | Spill heights, retained water and flooded area on a height grid |
| [treedists](treedists.blade) | Sums of weighted distances and all tree medians |
| [treeguests](treeguests.blade) | Maximum invitation weight and number of optimal guest lists |
| [leafcode](leafcode.blade) | Prüfer codes and final edges of labeled trees |
| [subshades](subshades.blade) | Distinct and single-occurrence colors in each subtree |
| [gatewalk](gatewalk.blade) | Trips crossing each edge of a tree |
| [treecover](treecover.blade) | Fewest cameras covering a tree at distance one or less |
| [shorttags](shorttags.blade) | Shortest unique prefix of each suffix |
| [spellways](spellways.blade) | Ways to spell a target by selecting letters from each prefix |
| [gramcost](gramcost.blade) | Replacements needed to turn each window into an anagram |
| [tandems](tandems.blade) | Adjacent repeated blocks grouped by block length |
| [blockerase](blockerase.blade) | Repeated removal of runs of equal letters |
| [wordranks](wordranks.blade) | Lexicographic rank of each suffix among its distinct permutations |
| [boxloads](boxloads.blade) | Minimum truck capacity for each prefix of a line of boxes |
| [jumpcost](jumpcost.blade) | Energy and number of cheapest paths to each landing |
| [endpicks](endpicks.blade) | Optimal score and opening moves when taking turns picking from either end |
| [candyrows](candyrows.blade) | Minimum candy allocation under neighboring rating constraints |
| [changebags](changebags.blade) | Fewest coins and number of optimal multisets for each amount |
| [firstbloom](firstbloom.blade) | Earliest day to make each number of bouquets from adjacent flowers |
| [peelpoints](peelpoints.blade) | Layers of coordinatewise minima, with ties at coincident points |
| [farwalk](farwalk.blade) | Farthest Manhattan distance from each point and the sum |
| [midpairs](midpairs.blade) | Disjoint pairs of segments with a common midpoint |
| [halftri](halftri.blade) | Incidence counts for triangles with half-integer area |
| [trimarea](trimarea.blade) | Bounding box areas after dropping each point and ties for the minimum |
| [skipstop](skipstop.blade) | Walking distance saved by omitting each interior stop on a route |
| [deckalign](deckalign.blade) | Matches between ranks and positions after each rotation |
| [deckruns](deckruns.blade) | Passes to collect cards in rank order after each adjacent swap |
| [cardblocks](cardblocks.blade) | Contiguous blocks of consecutive ranks in any order |
| [flipdeck](flipdeck.blade) | Prefix reversals to sort a deck by rank |
| [gapjoins](gapjoins.blade) | Longest empty run as a deck determines which slots to vacate |
| [sightlines](sightlines.blade) | Visible pairs of cards and the count seen from each position |
| [rollcost](rollcost.blade) | Adjacent swaps to sort each rotation |
| [rangetree](rangetree.blade) | Depths in the maximum Cartesian tree |
| [swapsort](swapsort.blade) | Minimum arbitrary swaps before and after trading neighbors |
| [sortcuts](sortcuts.blade) | Independently sortable blocks of each prefix |
| [ranktrios](ranktrios.blade) | Frequencies of all six relative orders of three cards |
| [drawring](drawring.blade) | Shortest rotations to draw ranks in order |
| [bubblework](bubblework.blade) | Adjacent swaps on each pass of bubble sort |
| [stackdeal](stackdeal.blade) | Output order after one pass through a decreasing stack |
| [cardmex](cardmex.blade) | Sums of the smallest missing rank by window length |
| [rankleaps](rankleaps.blade) | Shortest paths to rank zero with jumps set by the current card |
| [tradegain](tradegain.blade) | Most inversions removed by one exchange from each position |
| [deckends](deckends.blade) | Fewest moves to either end needed to sort each set of low ranks |
| [deckfloor](deckfloor.blade) | Highest minimum rank among all windows of each width |
| [trickplay](trickplay.blade) | Lowest winning card or lowest discard against each target |
| [pairarcs](pairarcs.blade) | Crossings between arcs joining complementary ranks |
| [rankriffle](rankriffle.blade) | Position-weighted scores after repeated riffle shuffles |
| [deckbalance](deckbalance.blade) | Smallest score difference between two hands for each prefix |
| [deckorbit](deckorbit.blade) | Distance to the lowest position on each permutation cycle |
| [knockout](knockout.blade) | Elimination rounds and wins by the champion in a knockout bracket |
| [deckpark](deckpark.blade) | Distances to free slots around a circular parking lot |
| [dropwave](dropwave.blade) | Removal rounds for cards below their left neighbors |
| [deckmerge](deckmerge.blade) | Comparisons on each pass of bottom-up merge sort |
| [rankfold](rankfold.blade) | Total distance from sorted positions after each possible prefix reversal |
| [rankwait](rankwait.blade) | Completion times for round-robin jobs with lengths set by rank |
| [pulsepairs](pulsepairs.blade) | Pairs of set bits at every cyclic offset |
| [pulsegaps](pulsegaps.blade) | Distance to the nearest set bit around a ring |
| [pulsegroup](pulsegroup.blade) | Adjacent swaps to gather all set bits at each possible start |
| [pulseedits](pulseedits.blade) | Minimum flips to sort each binary prefix and number of optimal cuts |
| [pulsetaps](pulsetaps.blade) | Fixed-width toggles to clear a line of bits |
| [pulseways](pulseways.blade) | Alternating subsequences by length and final bit |
| [pulsevote](pulsevote.blade) | Synchronous majority updates around a ring |
| [pulsebalance](pulsebalance.blade) | Balanced intervals ending at each position and the first longest one |
| [pulsefill](pulsefill.blade) | Lit sites and connected runs as pulses spread around a ring |
| [pulsepack](pulsepack.blade) | Largest nonadjacent selections of set bits and their multiplicity |
| [pulsebands](pulsebands.blade) | Counts and total lengths of intervals by number of set bits |
| [pulseranks](pulseranks.blade) | Lexicographic rank and multiplicity of every cyclic rotation |
| [pulsequeue](pulsequeue.blade) | Waits, peak backlog and unused service slots in a FIFO |
| [pulsemirror](pulsemirror.blade) | Count and longest length of palindromes ending at each bit |
| [pulsecover](pulsecover.blade) | Shortest arcs covering each target number of set bits |
| [pulsebrackets](pulsebrackets.blade) | Properly nested bracket suffixes of every prefix |
| [pulsepaths](pulsepaths.blade) | Minimum tolls and counts of optimal paths with jumps of length one to three |
| [pulserain](pulserain.blade) | Trapped water volume after each terrain step |
| [pulsewords](pulsewords.blade) | Distinct and single-occurrence words by length |
| [pulsetraffic](pulsetraffic.blade) | Last move of each space when cars advance in parallel |
| [pulseholds](pulseholds.blade) | Highest load sustained for each duration and number of best windows |
| [pulseunique](pulseunique.blade) | Count and total length of distinct nonempty subsequences per prefix |
| [pulseruns](pulseruns.blade) | Fewest flips and number of closest signals for each exact run count |
| [pulseperms](pulseperms.blade) | Permutations matching a prescribed pattern of rises and falls |
| [pulsesource](pulsesource.blade) | Source counts for intervals observed through adjacent ORs |
| [pulseperiods](pulseperiods.blade) | Shortest period and number of nonempty proper borders of each prefix |
| [pulsereserve](pulsereserve.blade) | Starting fuel and first empty tank for each cyclic route |
| [pulseflips](pulseflips.blade) | Most set bits after inverting one nonempty interval and number of optimal choices |
| [pulsechains](pulsechains.blade) | Tilings with unlike dominoes and total domino count per prefix |
| [pulseislands](pulseislands.blade) | Longest run of ones and number of runs after each single deletion |
| [pulselevels](pulselevels.blade) | Pairwise height differences and equal heights along a walk |
| [pulsemedians](pulsemedians.blade) | Minimum total service distance and number of optimal depot sites |
| [pulsereverse](pulsereverse.blade) | Distinct results of one reversal and sum of their shortest reversal lengths |
| [pulsevanish](pulsevanish.blade) | Count and longest length of suffixes erased by equal pair cancellation |
| [pulsebursts](pulsebursts.blade) | Partitions into pieces with odd numbers of ones and total piece count |
| [pulsetowers](pulsetowers.blade) | Visible earlier towers and visible ties at each height |
| [pulsespray](pulsespray.blade) | Fewest nozzles covering each prefix |
| [pulseparts](pulseparts.blade) | Partitions with one set bit per block and the sum of their cut positions |
| [pulsedistance](pulsedistance.blade) | Hamming distance and position-weighted distance across pairs of windows |
| [pulselanes](pulselanes.blade) | Minimum numbers of alternating lanes starting with each bit |
| [pulsemissing](pulsemissing.blade) | Shortest missing subsequences and how many have that length |
| [pulseresidue](pulseresidue.blade) | Binary suffixes divisible by seven and their longest length |
| [pulsecycles](pulsecycles.blade) | Minimum swaps and longest cycle in a stable binary sort |
| [pulsewalls](pulsewalls.blade) | Largest rectangle under rising runs of ones and count of optimal intervals |
| [pulsetriples](pulsetriples.blade) | Masks and counts of equally spaced alternating triples by center |
| [pulseweave](pulseweave.blade) | Minimum adjacent swaps to alternate bits and number of optimal targets |
| [pulsehalves](pulsehalves.blade) | Steps and additions to reduce binary prefixes to zero or one |
| [pulsebreaks](pulsebreaks.blade) | Fewest flips to cap constant runs at two or three bits |
| [pulseindex](pulseindex.blade) | Lexicographic rank and count of words with the same population |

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

Before launching either benchmark, the report maps one sample row per
workload and one descriptor per batch of Blade output. This keeps the
batch table and storage for 101 pairs off the stack. Each interval uses
40 bits, enough for every allowed duration from 1 to
1,000,000,000,000 ns. The report restores 64-bit values before
calculating ratios and medians.

The report collects the final batches in helpers to keep the launch
code within the verifier's per-function limit. It checks the rows in
the same order as the C driver. It builds the report in a single
1 MiB buffer and publishes it only after all rows pass.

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

The boundary suites count one operation per outer iteration.
For example, a B+ tree operation in `pressure` inserts 128 keys and runs
128 lookups or removals. Each Raft operation runs one scenario from
fresh replicas. A short AEAD operation seals and opens one record.
`noise-first` times only the initiator's first flight. `noise-kk` includes
both participants, both flights and a 32-byte request and echo. The
altered reply and record cases stop at the failed authentication check.

The slab and tree references use flat tables. The timer reference scans
for the first minimum in insertion order, so a replacement loses its old
place on a tie. Each DNS operation expands every prefix of a pointer
chain. The reference prepends labels to an uncompressed suffix instead
of following the pointers.

The LZ77 reference maps bytes from two consecutive matches back to their
literal positions. For WebSocket, C hashes each frame directly while Blade
resumes partial writes and checks the reassembled message. Both hash
the wire bytes, including any ping between fragments. The rates compare
these workloads, not identical implementations of the codecs.

The generator rows use the same SplitMix64 seed and include the final
state in each checksum. One operation produces an integer, a tag and ID
pair, up to 127 bytes or a batch of 64 values. Chunk plans allow zero
lengths only in `gen-faults`.

## Scope of comparison

These rows compare work on the same inputs, not equivalent API guarantees.
The C parsers handle the benchmark formats, not arbitrary protocol peers.
The DNS rows include chains of up to 17 backward pointers and names
at the 255-byte limit. The CBOR profile rejects tags, indefinite lengths
and unordered or duplicate map keys. The HTTP/1 reader handles complete
requests with a Host header and rejects nonempty trailers. The HTTP/2
reader handles the client preface, SETTINGS and split DATA and HEADERS
frames. The control writer checks stream continuity and credit overflow.
CIDR parsing uses the system `inet_pton` for the address and C code for
prefix masking and route lookup. The subnet rows use `inet_ntop` for
address text. Their C table keeps longer prefixes first. A route value
of zero is distinct from a missing route.

The snapshot cases compare the checksum after each update, not just the
final value. The C reference uses bitwise CRC calculations. The probe
cases compare the Blade map against a compact list of live C entries.
The reference has no probe sequence or deleted slots.

The readings cases include the stop reason and byte count of every short
read. The C reference finds the next delimiter before computing the number
of full reads. Both implementations parse each assembled field as unsigned
decimal, signed decimal and hexadecimal, including the last field if the
input ends before a delimiter.

Each partition operation selects keys, sorts the selected prefix and
finds an insertion index after deduplication. The C reference copies
matching keys to a separate list and counts distinct keys below the
query. Both checksums include the sorted keys before and after deduplication.

A pump operation appends a variable input to a buffered writer, sends as
much as the ring can accept and polls a periodic consumer. The C model
keeps one array with a boundary between readable and pending bytes.

The reply cases vary status, reason prefix, payload size and available
space. They check every byte of the output and both guard bytes. The C
writer uses formatted headers and commits only complete responses.

The preface cases split the first HTTP/2 SETTINGS frame at every byte
and retry incomplete reads with space for the entire payload. The C
reader evaluates each prefix from scratch. The checksum covers bytes
consumed, read and end statuses, payload storage and final frame fields.

The CSV and RESP readers process every prefix as a final input. In the
Blade fixtures a caret stands for a carriage return. The C CSV reader
scans a complete field before calculating the byte where a short read
must stop. It checks progress before and after the retry. The C RESP
reader uses recursive descent. Each completed item contributes its tag,
position, depth, frame offset, value and payload to the checksum.

The LZ77 block rows check the status, size and full destination buffer,
including any prefix written before failure. The C RESP writer consumes
one tree in preorder and stages up to 128 bytes. It reports the required
size even when the destination is too short.

The HTTP/2 writer starts a new connection per operation. Its SETTINGS
payloads are empty or set the concurrent stream limit. The WebSocket
reference stages a frame before copying it out in up to two writes.
It fragments binary messages only. The checksums include write progress
and the contents of the output buffer.

The C trace model compacts the queue after each removal instead of
wrapping the stored bytes. Each queue operation tries six appends and
then drains the queue. The decoder rows each check one frame. The bad
version case recomputes the checksum to isolate the version check.

The DNS record rows start with a compressed owner name. They check the
wire length consumed and the entire output buffer, including bytes beyond
the written record. The C reference expands names directly in wire format.
It rejects compressed SRV targets but accepts compressed CNAME targets.

One dispatch operation covers a sequence of events through closure or a
terminal error. The checksum includes the pending bytes on each write.
The queue rows compare a byte ring with a compacted FIFO and a timer heap
with a stable sorted list. Timer handles are opaque. The rows check
cancellation results, deadlines and expired tags rather than handle values.

The integer reader accepts mixed-case hex. The byte decoder accepts only
lowercase hex. `hex-short` and `base64-short` each count a complete encode
and decode of 0 to 64 bytes as one operation.

Partial buffer reads include the byte count and stop reason in the checksum.

The CSV rows check consumed and written lengths independently. `csv-round-trip`
writes and reads one field per operation.

The C path normalizer handles the absolute test paths, which use only
unreserved percent escapes.

The B+ tree range rows limit output by the shorter of the key and value
buffers.

The [rate limiter](../../../examples/rate_limiter/quota.blade) handles
two tenants at 125 ms intervals. The C reference tracks each tenant's
last four grants in a FIFO. Neither tenant reaches the idle timeout.

The multiplexer implements stream opening, data and credit updates. The
reactor drives a nonblocking Unix socket pair. The configuration parser
handles the benchmark's unescaped strings, booleans and decimal integers.
The `consensus` row uses two replicas in a three-member cluster with no
failed deliveries. The `raft-` rows also exercise competing candidates,
restarts, reordered messages and higher terms. Sorting uses `qsort` in C.

The C reference for the branch rows keeps a sorted array of 128 entries.
Each operation builds a fresh index. The checksums cover the insertion
results, sizes, extremes and a final ordered scan, including zero values
and keys at both ends of the unsigned range.

The alarm rows attempt to schedule 96 timers while moving a virtual clock. Each
step polls one timer and the final drain checks the remaining deadlines
and tags. Time crosses the 32-bit boundary but saturates at the 64-bit
limit. The C clock uses the same sorted queue as the queue rows.

The name rows write uncompressed labels after expansion. A compression
pointer must refer to an earlier segment outside the header. The checksums
cover the bytes consumed and the full destination, even on failure. The
response rows match one question and fold case only for ASCII letters.

The address rows parse every prefix of each URI fixture. They distinguish
an absent component from an empty one. The C parser handles ASCII inputs
shorter than 128 bytes and uses `inet_pton` for IPv6 literals. The query
row also splits and decodes the values. The canonical path row normalizes
the parsed path, not the whole URI.

Each CIDR operation parses 16 inputs or runs one routing scenario. A
scenario attempts 258 inserts from text, then makes 64 lookups. The C
reference stores parsed networks in separate IPv4 and IPv6 binary tries
with a shared 256-route limit. Its node pool fits the shared prefixes
in these fixtures, not arbitrary sets of 256 routes.

The markup rows compare the status, used and required sizes, nesting depth
and output bytes. The C writer supports the fixture tags (`span`, `div` and
`br`) and attributes (`title` and `class`). It stages each write before changing
the buffer. A failed write can be retried with more space. Measuring uses
the same validation without writing bytes.

One page queue operation reserves a subset of 64 pages, runs 192 ticks
and drains the queue. Each tick completes a scheduled burst, attempts
to allocate one page and samples a logical position in the FIFO if it is
not empty. Both drivers check the reservation mask after the drain.

Each S-expression operation parses one complete prefix and checks token
kinds, spans, bytes, depth and the final status. The C reader handles the
ASCII fixture grammar, including line comments and quoted strings.

Configuration rows alternate complete documents and prefixes in the same
table. The checksum covers status, storage use, typed values and lookup of
`port` in section `net`. The C reader handles the fixture subset of ASCII
names, LF-separated assignments and unescaped strings.

The derivation rows use public test keys. One operation derives up to
8,160 bytes and checks the output and both guard bytes. The C driver
applies the 1,024-byte context and 255-block output limits before calling
OpenSSL. Rejected requests must leave the entire buffer unchanged.

Each JSON operation writes an array with or without a leading `false`.
The next item gets 0–63 bytes of space. A failed write retries the raw
text as a quoted string with a larger buffer. The checksum includes the
first write count and the full destination, including unused bytes.

Each port operation drives a local Mux sender without incoming credit.
It retries short data and close frames and attempts to send after a
half-close or reset. Both drivers check the status, byte count and full
output buffer for every frame.

Each scalar cut scans every offset, including the end of the prefix. The
checksum includes the input bytes, decoded values, widths and whole-prefix
count. The C reference derives widths by counting leading one bits.

Each recoding starts with canonical text. Dropping the last byte leaves
the destination unchanged. Invalid symbols or nonzero padding bits clear
only the requested output range. The checksum includes the supplied text
and the entire 64-byte destination.

Each rank operation sorts rows by signed key, then by descending row ID.
For eight queries the C driver counts smaller and equal keys. Blade finds
both boundaries with a sentinel ID and two binary searches.

Each bit refill starts with all slots occupied. It attempts 64 releases and
64 first-free insertions. The C model keeps one byte per slot and moves its
cursor only during refill.

The duplex fixtures deliver accepted frames in two fragments. The checksum
covers both peers after every attempted send. The C model tracks
outstanding bytes in each direction and a shared close state.

Request rows encode a POST with one Host header and one framing header.
The byte limit per read ranges from 1 to 37. The C reference splits each
header line and body separately to predict event kinds and consumed
lengths.

Each CBOR map has two byte-string keys and two Boolean values. The reader
gets a prefix followed by the whole map. The C reference predicts item
boundaries from the schema and compares the encoded keys. The checksum
covers the wire bytes, cursor positions, depth, item fields and status,
including repeated errors after an invalid key.

Each echo operation starts a partial write and offers a second header
before the first frame drains. The C reference predicts the read and
write ranges from the two frame lengths. EOF permits a final write.
Reset and malformed acknowledgements stop progress immediately.

Each drain operation performs 32 writes and reads, then pops the remaining
queue one byte at a time. The C reference shifts unread bytes to the front
of a linear buffer. A short read must preserve the previous contents of
the unread part of the destination.

Each packet skips a gap between two spans. Blade appends a little-endian
checksum to each running state, first as written and then with one bit
flipped. The C reference assembles each packet and recomputes both
checksums from scratch using bitwise polynomial division.

Each URI operation normalizes a path twice, first with 0–32 bytes and
then with 64 bytes. The C reference uses a stack of component offsets.
It handles the fixture escapes for dot, tilde, colon and slash. Rejection
must leave the destination unchanged, including bytes from the first pass.

Each intersection sorts two lists and looks up each distinct left key
in the deduplicated right list. The C reference records membership in
two bits per key and scans the key space once. The checksum includes the
insertion ranks, matching keys and counts of removed duplicates.

IPv6 tables admit one to four distinct keys. The host bit changes on
replacement without changing the prefix. The C model predicts the keys
that fit and compares the winning route for each of five lookups.

Each vote starts with a nonempty log from term one. The first candidate
has an older, shorter, matching or newer log. The C model predicts which
candidate wins the vote across a restart and whether the next timeout
can advance the term.

Close frames carry a two-byte status and a two-byte reason. The C model
checks the code before the reason. A repeated read must report the same
error or a closed stream without consuming another byte.

Each JSON string is split before its closing quote. The C model predicts
the first invalid byte or the end of the token. The checksum includes
both reader offsets, event bounds and the status on a final empty read.

Window updates follow an empty SETTINGS frame. The C model uses a wider
sum to decide whether the selected connection or stream can accept the
increment. A second credit call must leave the first decision intact.

The second trace record always wraps around the end of a 65-byte ring.
The C model builds it in wire order. Both drivers check the popped event
and replay the frame with and without changes. A bad length or reserved
sequence must leave the destination intact even with a valid checksum.

The ring starts full at every possible head position. After removing up
to 64 items, each run tries to append a burst, scans the ring backwards
and drains it forwards. The C model keeps the items in a flat array and
compacts it once before the burst.

The memory host starts each channel at the same offset. One or more
channels fail on the first transfer. Both rounds check positions, return
values and whole buffers, including bytes beyond the transfer limits of
16 for reads and 65 for writes.

Each DNS reply changes bit 5 in one label byte. Only ASCII letters can
still match the query after that change. The reply must keep the modified
byte when written back, even when both spellings match.

The anchor cases vary host label lengths through 64 bytes and try ports
0, 1, 65535 and 65536. When the writer rejects a URL or runs out of space,
the next attempt uses a valid URL and a full buffer. The C model formats
the escaped tag directly and checks the output after each attempt.

Padded DATA frames consume credit for every payload byte, including
padding. Modes 0 and 1 lack one byte of connection or stream credit,
respectively. Modes 2 and 3 have exact or excess credit. A reset on
another stream tests whether the reader can continue after the debit.

Each Mux peer sends two DATA frames against one 64-byte grant. If the
second frame exceeds the remaining grant, the receiver must stop after
its header and ignore a ping. The same ping must work after reset.

The encoding cases leave a guard on either side of most output windows.
Both drivers check all 120 bytes after each write attempt. Base64 uses
all three padding widths. The C reference reads six bits at a time and
uses the original bytes as the expected result of decoding both formats.

The unsigned sort cases place duplicate keys at opposite ends of the
64-bit range. The C reference counts each key and visits the counts in
numeric order. The checksum covers every sorted value and the result of
32 searches, each followed by a search for a missing neighbor.

Updates replace existing values without changing the number of keys.
The C reference stores one value for each multiple of three and uses the
next slot for a lookup between keys. A final insertion of the largest
64-bit key must fail only when the tree already contains 128 entries.

Timers start close to the largest clock value. The first poll follows a
backward clock request, the second stops one tick short of the limit and
the last advances beyond it. The C model counts ticks down to zero and
visits simultaneous events in insertion order.

A moving zero run competes with two trailing zero groups. The C reference
tries longer runs first and resolves ties from left to right. Window
sizes cycle through 0–43 bytes. After the address write, the same buffer
holds a CIDR prefix with host bits cleared. The checksum includes the
parsed network and the contents of the buffer after each write.

Each query ends its first value with a percent-encoded high byte. Both
drivers check the field boundaries and include the whole destination
after each decode. Two cuts inside the last escape and one short output
must leave that destination unchanged before an exact-size retry.

The Adler-32 inputs have seven high bytes for every varying byte. The
C reference reduces both sums modulo 65521 after every byte. Blade
pauses at a split near 2 KiB or at the last byte. The checksum covers
both the state before and after an empty update and the final sum.

PBKDF2 uses explicit byte lengths, including for inputs with a leading
zero. The salt plus its four-byte block counter can cross the SHA-256
padding boundary. Output lengths include one byte of the fourth block.
The three iterations keep this a short test of public fixtures, not a
recommendation for password storage.

The log buffer starts with up to 31 bytes in use. Each attempt checks
both the cursor and all 65 backing bytes. A bad tag and a one-byte
shortfall must leave the log unchanged. The next line fits exactly,
and the final attempt has no room. C uses snprintf and excludes its
terminating zero from the stored line.

The SRV record points to a previous owner name at byte 12. Its target
is an uncompressed label. The C reference copies the name and record
body separately. The checksum includes both the compressed read length
and the expanded write length, the numeric fields and every output
byte before and after a retry with exact capacity.

Each lease holds a slab page until its timer fires. Starting with all
64 pages in use, the driver expires a batch and renews those pages in
allocation order. C sorts by deadline and insertion order. The checksum
tracks the generation of each page, the deadline and the occupancy mask
through the last expiry.

The JSON split falls inside a four-byte literal. The C model predicts
cursor positions and event spans from the shape of the document. At
depth 64, a sibling object exceeds the depth limit. A mismatched brace
and an absent closing bracket instead produce syntax errors. A final
empty read checks that the terminal status persists.

The DNS header uses six network-order words. When the input length is
outside 12 through 65,535, the reader must leave all six fields intact.
The writer toggles two flags and rotates the four counts. The checksum
includes the last visible byte of each window and the bytes after the
header, even if the write failed.

Each IPv4 address has four three-digit octets. The driver replaces one
with a leading zero, an out-of-range value, a sign or a space. After
restoring the address it tests a route against the original address and
a copy with one bit changed. C checks the inclusive address interval.

Each sliding copy first falls one byte short of the requested size.
The second attempt has enough space but still fails above 4,096 bytes.
The driver fills the exposed prefix and copies at most 4,096 bytes back
in the opposite direction. C uses memmove. The checksum includes all
bytes in the two windows after each attempt.

Each memory file lookup first changes the last byte of the path, then
sets the last byte of both names to zero. Neither lookup should touch
the destination. The driver restores the original name and retries the
read at full length and one byte shorter. The shorter path fits even
when the original path exceeds the 4,095-byte limit.

The two dot products pair 64-bit weights with different windows of the
same bytes. A third calculation splits the shifted window at every
possible position, including empty prefixes and suffixes. Blade resumes
from the prefix sum. C adds both partial sums modulo 2^64.

Each JSON object has two members. The second key includes a zero byte,
another control byte, a quote or a backslash. The first attempts to
write the key and value allow space for the token but not its separator.
The checksum covers the whole output after these attempts and after the
object closes. A close between the key and its value must fail.

Each binary comparison uses two copies of the same bytes, including an
interior zero. One copy has a byte selected by the iteration number and
XORed with a mask. For each cut the checksum includes the exact signed
difference in both length orders, not just the ordering of the strings.

The decimal reader tries each prefix of a field with up to 20 digits.
The last digit varies to cover both sides of the signed 64-bit limits.
Each accepted value is printed with one byte too little and then with
exactly enough room. The checksum includes the entire destination and
both guards after each attempt.

The relay peeks at up to 17 queued bytes and skips only the bytes that
the second ring accepts. The C reference keeps two linear queues. Both
implementations check the front and size of each queue after every
transfer, then drain all remaining bytes into the checksum.

Each S-expression contains one bare or quoted atom. The initial offset
leaves enough space to reach a different boundary in each workload.
A closing parenthesis ends the atom without consuming the delimiter.
The reader sees that byte again before the final space. A further call
checks that completion or overflow is permanent.

The extrema suite slides 16 windows over the same scores and varies the
window length. Blade finds the first minimum and maximum and searches
backward for each tied score. C tracks both positions in one pass.

The draw suite uses each signed sample and an independent unsigned
offset to choose the next pair of bounds. The wide cases include the
entire signed domain, where the interval size wraps to zero in a 64-bit
word. The checksum includes the final generator state.

The cache looks up 128 keys. Every fifth request returns to key zero.
Blade promotes hits to the tail of a ring and recycles a slab page on
eviction. C moves entries in a flat array. Both drain the cache in order
from the least to the most recently used key.

Each tick admits at most one request. A client's hold time depends on
its identifier. Only four different delays are possible, so at most
four timers can expire on one tick. The checksum includes the admission
decision, number of active clients and full bitmap after every request.
C rebuilds the bitmap from an array of deadlines.

The timestamp lookup uses two B-trees with opposite key orders. Each
query takes the nearer of the two lower bounds. A tie goes to the
earlier timestamp. C checks all timestamps for each of the 32 queries.

The ticket queue uses priority as the timer deadline and preserves
arrival order on ties. A bitmap of delivered tickets gives the number
of earlier tickets still waiting. C counts the same inversions with
insertion sort. The checksum also includes the largest gain in rank.

The run encoder writes length and value pairs to a byte ring. The first
and last runs can be short. With one byte per run the longest input
fills the ring. C uses a linear buffer. Both checksums cover every pair
and the full decoded output.

Each invoice ends with its total on a separate line. A negative price
marks a credit. The reader multiplies the quantities by the signed
prices and compares their sum with the final line. C writes the lines
with `snprintf` and reads the fields with `strtoimax`.

Intervals include their start tick and exclude their end tick. Blade
sorts endpoints with ends before starts at each tick. Touching
intervals belong to the same busy period. C sums a difference array
one tick at a time. Both record the first peak and total time at the
peak, even when it recurs in different periods.

The frequency window holds the last 1, 7, 16 or 31 observations. Blade
uses a ring for arrival order and deletes a map entry only when the
last copy leaves. C indexes a frequency array by key. Each of the 96
updates contributes the new key, its multiplicity and the number of
distinct keys to the checksum.

The binary frame replaces each zero with the length of the next run
plus one. An initial length byte describes the first run. A run fits
in one code because the input has at most 253 bytes. Blade copies
whole runs. C decodes with a countdown. Both check the recovered
buffer and fold the encoded and decoded bytes into the checksum.

The path starts at `/root` and ends with `/end`. Each new letter is followed
by a parent, a current directory or an escaped tilde. A parent can be
literal or partially escaped. Blade normalizes the whole path. C stores
output offsets on a stack and restores the last one on a parent. The
checksum covers both the original path and the normalized path.

The Base64 writer ends every line with CRLF, including the last line.
The column limit is a multiple of four so a quartet never straddles a
break. Blade removes the breaks before decoding. C reads six bits at
a time from the wrapped text. Both verify the decoded bytes and fold
them into the checksum after the complete wrapped text.

Each calendar contributes six reservations to a 128-tick day. Blade
shifts the busy bitmap back by each offset in the meeting and blocks
starts that would cross the end of the day. C scans for consecutive
idle ticks. The checksum includes occupied ticks, the number of valid
starts, the first start or 128 if none exists, and every valid start.

Each grid operation places up to eight beacons. Blade starts a single
breadth-first search from all the beacons, marking each cell as it
enters the queue. C computes Manhattan distances to each beacon. The
checksum includes the distance of every cell in row order, the greatest
distance and the number of cells that far away.

Each median operation covers 24 windows. Blade sorts a copy of each
window. C tracks a sliding histogram and takes the lowest score at
which the cumulative count reaches half the window size. Both record
the score, its frequency and the sum of absolute differences from it.

Each group of 32 keys starts with one complete key. Each following key
stores its shared prefix length and the bytes after the prefix. Blade
compares byte slices. C counts the low bytes up to the highest bit that
differs. Both check the encoded length, wire bytes and recovered keys.

Each reading starts from the previous value or zero for the first
reading. Zigzag encoding maps negative differences to odd numbers and
other differences to even numbers. Blade writes the low seven bits
first and decodes from a byte ring. C scans a linear buffer. Both
verify every reading and include the encoded bytes in the checksum.

Each graph row starts as a bitmap of direct neighbors. Blade visits
each possible intermediate vertex and merges its row into those that
can reach it. C searches from every vertex with a stack. Both check
the direct edges, all reachable sets and their sizes, and the number
of vertices that can reach themselves by at least one edge.

The first two jobs start together. Every other job waits for one or
two earlier jobs. Blade clears prerequisite bits as timers expire and
schedules each job when its last bit clears. C visits jobs in ID order
and takes the later finish time of the prerequisites. Both record each
start and finish time and the duration of the whole schedule.

In each round a cursor skips live seats before removing one. The
cursor resumes immediately after the removed seat. Blade marks the
removed seats in a bitmap. C shifts the remaining seats together.
The checksum covers the entire elimination order, including the last
seat in the circle.

Each item adds a positive weight and value. Blade scans capacities in
descending order so it cannot take an item twice. C tracks the lowest
weight for each attainable value instead. Both record the best value
at every capacity, the first capacity that reaches the final value and
the number of improvements. Blade counts those improvements in a bitmap.

Blade merges each rectangle into row masks, then counts boundary bits
between adjacent rows and columns. C adds signed corner markers and
sums them along both axes. Each covered cell contributes four edges
minus two for each covered neighbor above or to the left. Both record
the covered cells on every row, the total area and the perimeter.

For every left edge, Blade extends a rectangle while tracking the
shortest bar in its span. C maintains a stack of increasing heights
and closes rectangles when a shorter bar arrives. The checksum covers
the bar heights, the maximum area and a bitmap of all left edges that
attain it.

Blade places two copies of each key side by side and compares windows
of the original length as unsigned bytes. C compares two candidate
starts at a time and skips starts ruled out by a mismatch. Both choose
the earliest start on a tie and record its index and the rotated key.

A border is a nonempty proper prefix that also ends the string. The
input repeats a short pattern. Two of every three seeds flip one high
bit. Blade compares overlapping prefix and suffix windows directly.
C follows links from each prefix to its longest border. Both record
all border lengths in descending order and their count.

The increasing-subsequence rows record the longest strictly increasing
subsequence ending at each position and mark every position that sets
a new record. Blade keeps the smallest possible final value for each
length and uses binary search to update it. C checks all earlier
positions with smaller values. Equal values cannot extend a sequence.

The catchment rows measure how much water a height profile can hold.
Blade compares the tallest bars to the left and right of each cell.
C fills one level at a time between the outermost bars at that height.
The checksum covers the profile, wet positions, volume, greatest depth
and number of wet cells.

The graph rows count triangles through each vertex and in the whole
graph. Blade intersects the neighbor sets at both ends of each edge.
C visits each triple once. The grid rows group land cells connected by
horizontal or vertical steps. Blade expands each component with bit
shifts that exclude row wrap. C uses a queue. Both record each component
mask and size in order of the first cell in row-major order.

The palindrome rows include all matching spans of at least two bytes.
Blade compares windows against the reversed string. C expands outward
from each center. Both record the count and longest length at every
start. The token rows record the shortest suffix of each prefix that
contains every required token, or zero if none exists. Blade searches
backwards for each token. C tracks frequencies in a sliding window. An
extra token counts toward window length but need not occur.

The temperature rows record how long each day waits for a strictly
warmer one, or zero if there is none. Blade stores readings in reverse
order. For each higher temperature it finds the last matching byte in
the prefix, which is the nearest later day at that temperature. C keeps
a stack of days that have not yet seen a warmer reading.

Blade pairs each closing parenthesis with the latest unmatched opener.
C searches backwards, skipping an opener for each intervening close.
Both record the distance at each matched close, the opening and paired
position masks, and the number of unmatched parentheses.

For each square size, the grid rows record a mask of all valid upper
left corners and its population. Blade combines four adjacent squares
to find the next larger ones. It masks the last column to prevent row
wrap. C computes the largest square at each corner from its neighbors.

The transport rows match unit supplies to unit demands along a line.
Blade sorts and pairs the locations in order. C tracks the surplus at
each cut between sites. A positive surplus must travel right and a
negative one must arrive from the right. Both record total travel in
each direction.

The shared-run rows compare a byte string with a rotated copy in which
every fifth byte is replaced. For each start in the original, Blade
searches for successively longer windows. C tracks common prefixes for
all starts in the second string. Ties favor the earliest offset. If no
byte matches, the offset equals the string length.

The jump rows allow every forward step up to a position's jump limit.
Blade finds the first reachable predecessor that can jump to the target.
This gives the shortest path because distances never decrease. C tracks
the end of each reachable prefix by jump count. The checksum records
each limit and distance, using the input length for unreachable targets.

The dial rows record the clockwise distance from each distinct mark to
its successor, including the gap across zero. Blade sorts and removes
duplicates. C scans an array of occupied ticks. Both record the largest
gap, its lowest starting tick and the number of gaps of that size.

For each end position, the sum rows count nonempty spans with a given
sum. The values are nonnegative, so Blade can use two binary searches
to count equal prefix sums. C keeps a frequency table. Both exclude the
current prefix from the search so that a zero target never counts an
empty span.

The grid path rows start in the upper left corner and allow steps to
the right or down. Blade checks a bitmap for walls and sums the counts
from the cells above and to the left. C visits each possible path.
Both record the wall mask and the number of paths to every cell.

The cellular automaton uses the left, center and right bits as a
three-bit index into the rule, with the left bit most significant.
The two ends are neighbors. C updates one cell at a time from the
previous state. Blade combines masks for each pattern the rule accepts.
Both record the initial state and 16 updates, including the number of
live cells at each step.

The move-to-front rows start with symbols in ascending order. Blade
finds each symbol and shifts the preceding bytes one place to the right
with an overlapping copy. C updates a table of ranks instead. Both
record each symbol and its rank before the move, then the final order.

The zigzag rows distribute bytes down a column of rows and back up,
visiting each end row once per cycle. Blade tags each byte with its row
and filters the sequence by tag. C calculates the offsets of each visit
directly. Both record the length and contents of each row in order.

The team rows minimize the difference between the highest and lowest
scores of a fixed number of candidates. Blade sorts the scores and
checks consecutive windows. C slides a range over a histogram. Both
record the minimum difference and a mask of all lowest scores that
achieve it. Too few candidates give a difference of 64 and an empty mask.

The line coverage rows count how many intervals of a given width are
needed to cover all requested sites in each prefix. Blade starts an
interval at the first uncovered site. C ends an interval at the last
requested site and adds the cost of covering the remaining prefix.

The price rows count consecutive days ending today with prices no
higher than today's. Blade searches backward for the last strictly
higher price. C combines spans on a stack of decreasing prices. Both
record each price and span, then the earliest day with the longest span
and its length.

The blur rows average each square neighborhood after clipping it to the
image. Blade uses four lookups in a table of rectangular prefix sums.
C adds horizontal sums vertically. Both round down after summing the
whole neighborhood and record a mask and count of averages at least 128.

The four-cycle rows allow edges between opposite vertices. For each
possible opposite vertex, Blade counts pairs of common neighbors using
an intersection of bitmaps. C checks the three possible cycles on each
set of four vertices. Both record the degree and cycle count at each
vertex and the total number of cycles.

The subsequence rows compare each prefix of the first byte string with
the entire second string. C stores the best length for every pair of
prefixes. Blade updates one row from right to left. It uses the last
match for each new byte to leave as much room as possible for earlier
matches. Unlike a shared run, a subsequence can skip bytes.

For each key, Blade counts earlier keys that are strictly greater.
C uses a Fenwick tree to count keys at or below the new key and
subtracts that count from the number of earlier keys. The sum of these
inversion counts is the minimum number of adjacent swaps needed to
sort the keys.

Each load window starts at a different site on a ring. Blade repeats
enough sites to sum each window as a contiguous slice. C subtracts the
departing load and adds the arriving load. Both record all sums, the
first start with the greatest sum and the number of starts that tie.

An insertion, deletion or substitution costs one edit. For each prefix
of the first string, both implementations record its edit distance to
the second string. They also record the length and distance of the
closest prefix of the second string, including the empty prefix. Ties
go to the shortest prefix. Blade updates one row in place. C fills a
table by columns.

Water connects to the sea through horizontal and vertical neighbors.
Blade expands a mask from the boundary and checks each side of each
land cell. C searches from a border of water around the grid. Both
record the land and sea masks, the number of lake cells and the length
of coastline. Land edges on the grid boundary count as coastline.

Each palindrome partition splits a prefix into nonempty palindromes.
Blade compares candidate suffixes with reversed slices. C expands
around letter and gap centers from left to right. Both record the
fewest pieces and the number of partitions with that many pieces.

Each rope join costs the sum of the two lengths. To minimize the total,
both implementations repeatedly join the two shortest ropes. Blade
sorts the original lengths and takes from the fronts of two queues.
Joined lengths arrive in nondecreasing order, so the second queue
needs no sorting. C maintains a min-heap. Both record each pair of
lengths and the total cost.

The key rows record the initial bytes and the next eight permutations
in lexicographic order. The greatest key wraps to the least. Blade swaps
the byte before the longest nonincreasing suffix with the rightmost
larger byte and reverses the suffix. C counts symbols from the end and
rebuilds the suffix in ascending order.

The majority rows record each vote, the winner of the prefix and the
number of prefixes with a winner. Votes range from zero to eight. A
winner needs more than half the votes. Nine means there is no winner.
Blade cancels pairs of unequal votes and counts the remaining candidate
in the prefix. C tracks the leader with a frequency table.

The fuel rows visit every station in order, collecting fuel before
paying the same cost for each leg. Blade finds the largest drop below
the starting balance over a lap using a window of prefix sums. The
initial offset covers the greatest possible deficit over two laps.
C works backward to find the reserve needed for each suffix and adds
the constraint for the wrapped part of the trip. Both record the fuel
at each station, each minimum reserve and the mask and count of starts
that need no reserve.

Lamps illuminate their own cell and shine in four directions until
a wall or the edge of the grid. Blade expands separate horizontal and
vertical masks one step per round. C traces rays from each lamp. Both
record the walls, lamps, two coverage masks and number of lit cells.

The code rows count ways to split each prefix into decimal numbers
from 1 to 26. A zero is valid only at the end of 10 or 20. Blade
parses each pair of adjacent digits and combines the counts for the
previous two prefixes. C propagates each count forward to valid code
endpoints. Both record every digit and prefix count.

The wiring rows minimize the total Manhattan distance needed to connect
all points. Blade grows a tree by adding the closest point outside it.
C processes edges by length and joins separate components. Different
trees can minimize the cost, but the sorted edge lengths agree. Both
record the coordinates, sorted lengths and total cost.

The coin rows record each coin and the least positive sum that no
subset can make. Blade sorts the coins and tracks the first missing
sum. A coin no larger than that sum extends the range of reachable
sums by its value. C marks reachable sums from largest to smallest
for each coin so it cannot use the same coin twice.

The elbow rows count triples of marked cells with a right angle at
the middle cell. Blade multiplies the number of other marks in its
row by the number in its column. C pairs the two endpoints and tests
whether the corner is marked. Both record the grid, the count at each
cell and the total.

The run rows allow a fixed number of bad samples in a run. Blade uses
the positions of bad samples to find the longest valid suffix of each
prefix. C advances the start of a window until it meets the budget.
Both record each sample and suffix length, then the start and length
of the earliest longest run. An empty run starts at zero.

A seam visits one cell per row from top to bottom. Each step stays in
the same column or moves one column left or right. Blade adds the cost
of each cell to the least cost of reaching a predecessor. C enumerates
complete seams. Both record the grid, the minimum cost at each bottom
cell and the leftmost cheapest endpoint and its cost.

The ring rows choose seats for maximum reward. Neighbors cannot both
be chosen, including the first and last seats. Blade leaves each seat
empty in turn and solves the remaining line of seats by keeping the
best totals for the previous two prefixes. C enumerates valid subsets
and updates the total for each seat left empty. Both record the rewards,
the best total for each gap and the first best gap and its total.

The orbit rows follow successors from each vertex until a vertex
repeats. Blade marks visited vertices and finds the first occurrence
of the repeated vertex in the path. C uses two walkers at different
speeds to locate the cycle. Both record the successors, the tail
length, period and cycle entry for each start, and the number of
vertices on cycles.

Each boat holds at most two passengers. Blade sorts the weights and
pairs the heaviest remaining passenger with the lightest if they fit.
C counts passengers by weight. For each threshold above half the limit,
it compares the number at or above that weight with the number light
enough to join them. The greatest shortage counts heavy passengers who
must ride alone. The rest can pair up except for one passenger if the
remaining count is odd. Both record the weights and the minimum number
of boats.

Bookings may touch at their endpoints. Blade considers each finish time
in order and adds each booking's reward to the best score at its start.
C checks subsets for overlapping slots using bitmaps. Both record the
bookings, the best reward by each deadline and the earliest time the
final reward is attainable.

The tiling rows record blocked cells and the number of complete tilings
up to each column. Blade tracks which cells in the next column already
contain half a horizontal domino. C tries each placement at the first
uncovered cell. A fully blocked strip has one tiling, the empty one.

A wildcard matches exactly one of four symbols. Blade advances all
matching pattern prefixes together using one mask per symbol. C checks
the pattern at every possible start. Both record the pattern, the input
symbols and the mask and count of match endpoints.

The trading rows allow at most one share at a time. Blade tracks the
best balance with and without a share. It offsets the first balance by
64 so it can represent a purchase before the first sale. C tracks the
break-even price and charges a fee only once for a continuing rise.
Both record each price, the best realized profit to date and the first
day the final profit was possible.

The bit rows split each prefix into zeros followed by ones. Either part
may be empty. C counts wrong bits on each side of every possible split.
Blade tracks the minimum difference between ones and zeros to the left
of the split. Adding the total zeros gives the number of flips. Both
record each bit, the minimum flips and how many splits attain it.

An alternating subsequence can start with a rise or a fall. Blade
starts at length one, skips flat steps and adds one for the first
change and each reversal. C tracks the longest subsequences ending at
each position with a rise or a fall. Both record the values, the best
length after each value and the positions where that length increased.

A color swap can exchange any two positions. Blade sorts a copy and
counts pairs of misplaced colors that can exchange places to fix both.
The remaining misplaced colors form triples that take two swaps each.
C tries each swap that fixes the first misplaced color without moving
a correct one, then solves the remaining suffix. Both record the
original colors and the minimum swap count.

Removing a value scores the product of that value and its two nearest
remaining neighbors. A missing neighbor counts as one. Blade tries
each possible last removal inside each interval. C tries each next
removal from each set of remaining positions. Both record the values,
the best score and all positions that can go last for that score.

The cut vertex rows count connected components in an undirected graph
before and after removing each vertex in turn. Blade computes
reachability with one bit mask per vertex. C merges component labels
along edges. Both record the adjacency masks, the component counts and
the vertices whose removal increases the count.

For each new symbol, Blade advances the start of the distinct suffix
past the previous occurrence if it falls inside the suffix. C scans
backward until a symbol repeats. Both record the symbols, the suffix
lengths, the longest length and all endpoints that attain it.

Each job runs to completion. The shortest available job goes next,
with ties broken by input order. Blade scans unfinished jobs and jumps
over idle time. C keeps jobs in stable duration order and advances the
clock one tick at a time when idle. Both record arrivals, durations,
job IDs in service order, completion times and total waiting time.

Each resident walks along grid lines to a meeting site. C adds the
Manhattan distances at every candidate. Blade sorts the coordinates
independently. Each pair of outer coordinates contributes its separation
when the site lies between them. The two median intervals give every
optimal site. Both record the residents, the minimum distance sum, the
first optimal site in x then y order and the number of optimal sites.

For each pair of rows, Blade intersects the column masks. Each pair of
common columns defines a rectangle. Columns separated by the row gap
form squares, counted with a shifted intersection. C picks opposite
corners and tests the others. Both record the row masks and the counts
by height. Squares contribute to both counts.

Queens block sight beyond the first occupied square in each direction.
Blade remembers the previous queen on each line and credits both ends
of a visible pair. C follows each of eight rays until it reaches a queen
or leaves the board. Both record the board and the number of visible
neighbors for each queen in row order.

For each choice of rows, Blade counts the columns still needed to cover
all marks. C finds a maximum matching between rows and columns by
augmenting it as rows arrive. Its size equals the minimum cover size by
König's theorem. Both record each row mask and the minimum cover size
through that row.

A climb may step to any strictly higher orthogonal neighbor. Blade
processes cells in descending height order. C follows uphill paths
recursively and caches each result. Both record the heights and, for
each start, the number of cells on a longest climb and how many climbs
reach that length. A peak has one climb of length one.

Water escapes along orthogonal paths to the perimeter. A cell's spill
height is the lowest possible maximum height along such a path. Blade
starts the interior at the highest possible level and lowers it until
stable. C starts at the boundary and finalizes the lowest accessible
cell first. Both record ground and spill heights, total water volume
and the number of cells retaining water.

Each new tree vertex attaches to an earlier vertex. Where a span is
specified, only the last span vertices can be parents. A span of one
produces a path. Both implementations record the edges of each tree.

A tree median minimizes the sum of distances to all vertices. C walks
the tree from each vertex. Blade computes the sum at the root from
subtree sizes. Moving to a child shortens the distance to each vertex
in its subtree by the edge length and lengthens all other distances
by the same amount. Both record the edge lengths, the distance sums
and all medians.

A guest list cannot include both ends of an edge. Blade tracks the
best weight in each subtree with and without its root available. It
multiplies counts across children and adds them for tied choices.
C checks every subset, including the empty list. Both record guest
weights, the maximum total weight and the number of optimal lists.

The Prüfer code records the neighbor of the smallest remaining leaf
at each removal until two vertices remain. Blade finds the leaf with
a bitmap and its neighbor by maintaining the XOR of adjacent labels.
C recounts neighbors from an adjacency matrix. Both record the code
and the last edge in ascending label order.

Blade merges color masks from children into their parent. A color
repeats if it repeated in a child or appears on both sides of a merge.
C adds each vertex's color to a histogram at every ancestor. Both
record the vertex colors and, for each subtree, how many colors are
present and how many occur exactly once.

A gate lies on each edge. Blade counts both ends of each trip and
cancels them at their lowest common ancestor, the highest numbered
vertex in both ancestor masks. Summing from leaves to root gives the
load at each gate. C follows each path separately. Both record the
trip endpoints and the gate loads. A trip to the same vertex crosses
no gates.

A camera covers its vertex and all direct neighbors. Blade works up
from the leaves. When a vertex still needs coverage, a camera at its
parent covers at least as many remaining vertices as a camera at the
vertex itself. Blade adds a final camera if the root needs one. C tests
subsets of camera sites. Both record the minimum camera count.

The word rows record the input bytes as well as the results. A unique
tag is a prefix of a suffix that occurs nowhere else in the word.
Blade scans pairs of suffixes at each fixed separation from right to
left, tracking the length of each match. C sorts the suffixes and
compares neighbors. The shortest tag is one byte longer than the longest
shared prefix. Both record the shortest tag length at each start and
mark starts with no possible tag, which get length zero.

Spelling a target uses letters at strictly increasing positions. Blade
counts matches for each target prefix, updating longer prefixes first
so a letter cannot count twice in one spelling. C visits each matching
choice of positions and counts how often it ends at each letter. Both
record the target, the number of spellings in each input prefix and
the set of possible final positions.

Each anagram window has the length of the target. Blade counts missing
letters as the window moves. C sorts the window and target and pairs
up equal letters. Both record the target, the number of replacements
for each window, the minimum and all starts that attain it.

A tandem consists of two adjacent copies of a nonempty block. Blade
compares letters one block length apart. Each run of matches at least
that long ends a tandem at its last letter. C compares the two blocks
directly. Both record all starts by block length and the total count,
including overlaps.

Erasure removes a fixed number of adjacent equal letters at a time.
Blade pushes letters onto a stack and pops a complete block as soon as
it forms. C repeatedly deletes the rightmost block. Disjoint deletions
commute and overlapping deletions leave the same letters. Both record
the number of deletions, the remaining length and letters, and the
number of distinct letters left.

The rank rows record each suffix's zero-based rank and its number of
distinct permutations. C counts permutations by the first letter that
differs from the suffix, using factorials for the remaining positions.
Blade prepends one letter at a time. If the old suffix has W permutations
and the new one has length L with M copies of the added letter, the new
count is W times L divided by M. If S letters of the old suffix are
smaller, W times S divided by M permutations come before those starting
with the added letter. The rank increases by that amount.

The following six suites record the input values before the results.
Each operation solves one instance. The first label parameter gives the
row length or, for change, the largest amount to make.

Boxes must stay in order. Each truck takes a contiguous run, possibly
empty. Both implementations record the smallest common truck capacity
for each prefix. C tries every split before the last load. Blade searches
between the heaviest box and the total weight. For a given capacity,
filling each truck as far as possible leaves the shortest remaining row.

A jump moves forward at most the specified reach and costs the absolute
height difference. C visits every route from the first landing. Blade
finds the cheapest arrival from previous landings within reach and adds
the path counts for all ties. Both record minimum energy and path count
at each landing, starting with one path of cost zero.

Two players take turns picking one value from either end of a row. Both
maximize their own total. C evaluates the score difference recursively.
Blade solves shorter intervals first and subtracts the smaller of the
two possible opponent scores from the interval sum. For each prefix,
both record the first player's score and number of optimal openings.
A single value offers only one opening.

Each child needs at least one candy and more than either neighbor with a
lower rating. Equal ratings impose no constraint. C visits children by
increasing rating. Blade scans from both ends and keeps the larger of
the two requirements. Both record each child's minimum and the total.

Change uses unlimited copies of each denomination. C enumerates coin
multisets in nondecreasing order. Blade processes one denomination at a
time and updates amounts in increasing order so the same coin value can
be used again. Both record the minimum coin count and number of optimal
multisets for each positive amount. An unreachable amount gets 49 and
zero, since no target exceeds 48. The final value counts such amounts.

A bouquet needs a fixed number of adjacent flowers in bloom. Bouquets
cannot overlap. C considers skipping each flower or ending a bouquet
there. Blade scans each day in order, taking the earliest available
blocks from left to right. For every feasible bouquet count, both record
the first day it can be reached and the total flowers in bloom that day.

Each point workload processes 64 sequences of lattice points. The side
length bounds both coordinates, starting at zero. All checksums include
the coordinates in input order. Coincident points keep distinct indices.

The layer rows remove all coordinatewise minima at once and repeat until
no points remain. A point dominates another if both its coordinates are
no larger and at least one is smaller. C removes the undominated points
in rounds. Blade scans a grid where each occupied site adds one to the
larger depth from the previous row or column. Each point contributes its
round number starting at one. The last value is the number of rounds.

The farthest walk rows record the greatest Manhattan distance from each
point and the sum of these distances. C examines every pair. Blade uses
the extremes of the coordinate sums and differences.

The midpoint rows count ways to pair four distinct indices into two
segments with the same midpoint. C tests all three pairings. Blade
indexes prior pairs by coordinate sums. For a new pair it subtracts
matches sharing the earlier endpoint before adding any pairs ending
at the new point. The checksum covers counts by last index and the total.

The triangle rows count triples whose doubled area is odd. C computes
area parity for each triple. Blade groups points by the parity of both
coordinates. A triangle qualifies exactly when its vertices belong to
three different groups. Both record each point's incidence count and
the total number of qualifying triangles.

The bounding box rows omit each point in turn. C recomputes the four
extremes. Blade scans coordinate histograms after discounting one copy
of the omitted point. Both record each remaining box's area, the minimum
and the number of omissions attaining it. A line has area zero.

The route rows record how much Manhattan distance each interior stop
adds. C walks the route again without that stop. Blade checks each axis
separately. Excursions outside the interval between neighboring stops
cost twice the excess. Both also record the original length, the largest
saving and the number of stops tied for that saving.

The deck suites use 64 seeds per row. Cards have distinct ranks
starting at zero. Each new card trades places with a card among the
last `reach` positions, including its own. C starts with a sorted deck.
[Blade](deal.blade) builds the permutation one card at a time. Both
include the resulting deck in the checksum before the following results.

The alignment rows count matches between rank and position for each
left rotation. C checks each position after each rotation. Blade counts
how many cards need each shift to reach their own position. Both also
record the most matches and the smallest shift that attains that count.

The collection rows count left-to-right passes to pick up all cards in
increasing rank order. C repeats the scans for the original deck and
for each independent swap of neighboring cards. Blade counts descents
in the positions of successive ranks. Only a swap of consecutive ranks
can change the pass count. Both record each count and the minimum.

The block rows count contiguous blocks whose ranks form a consecutive
set. C tests for a single run of set bits in the rank mask. Blade tracks
the smallest and largest ranks as the block grows. Since ranks are
unique, their difference must be one less than the block length. Both
record counts for lengths two through the deck size and their sum.

The reversal rows place the largest remaining rank at the end of the
unsorted prefix. C flips the card to the front and then to the end.
Blade updates the position of each smaller rank under those reversals.
Both record two prefix lengths per rank down to rank one and the total
number of flips. Zero marks a skipped flip when the card was already at
the front or both flips when it was already in place.

The gap rows start with one occupied slot per rank and vacate slots in
deck order. C rescans all slots after each removal. Blade stores the
length of each empty run at its endpoints. A newly empty slot joins the
runs on either side. Both record the longest run after each removal and
the sum of those lengths.

Two cards are visible to each other if every card between them ranks
below both. C scans to the right for new record heights up to the first
taller card. Blade maintains a decreasing stack of ranks. Each new card
sees all the smaller cards it pops and the first taller card left on the
stack, if any. Both record how many cards each position sees and the
number of unordered visible pairs.

The rotation cost is the number of inverted pairs, or the fewest adjacent
swaps needed to sort the rotated deck. C marks the interval of rotations
that reverses each pair. Blade moves the first card to the back, losing
one inversion per lower rank and gaining one per higher rank. Both record
every cost, the minimum and the first left rotation that attains it.

The depth rows split each interval at its largest rank. That card is
the root, at depth zero for the full deck. C splits recursively. Blade
visits ranks from largest to smallest. A card's parent is the smaller
of its nearest higher neighbors, or the only one if there is just one.
Both record depths in deck order, the greatest depth and its first index.

The swap rows allow exchanges between any two positions. C puts each
rank in its final position and counts the exchanges. Blade subtracts
the number of permutation cycles from the deck size. Trading neighbors
splits a cycle or joins two cycles, changing the cost by one. Both record
the original cost, the cost after each independent neighbor trade, the
minimum and its first index. Index zero means no trade.

The cut rows maximize the number of blocks that can be sorted
independently to sort each prefix. C checks each cut by comparing the
maximum on its left with the minimum on its right. Blade keeps a stack
of block maxima. Each new card merges the trailing blocks with larger
maxima. Both record the counts and their sum.

The trio rows count triples of positions by the relative order of their
ranks, from 123 through 321 in lexicographic order. C visits each triple.
Blade fixes the first two positions and counts remaining ranks below,
between and above the pair. Both record the six counts and the number
of orders present.

The ring rows remove cards in increasing rank order. Each removal brings
the card to the front by the shorter rotation, moving forward on ties.
C walks a circular list in both directions. Blade counts surviving cards
before the target in the original order and tracks the front by index.
Both record twice each distance plus one for a backward rotation, then
the sum of the distances.

The bubble sort rows record the swap count for each left-to-right pass
and the total. C swaps adjacent cards. Blade counts how many larger
cards precede each card. A card moves left once per pass until all those
larger cards have passed it. A histogram gives the number still moving
on each pass, including zero for the last pass.

The stack rows pop all smaller cards before pushing the next card.
Blade maintains the stack and empties it after the last card. C splits
at the largest rank, which empties the stack on arrival and comes out
last. It processes the left and right parts recursively. Both record the
output order and the number of ranks in their sorted positions.

The missing rank rows find the smallest nonnegative rank absent from
each contiguous window. C tracks the first missing rank as each window
grows. Blade counts windows covering all ranks from zero through each
successive rank. A window missing rank three but containing zero, one
and two contributes once for each of those three ranks. Both record
the sum for each window length and the overall sum.

A leap moves left or right by the rank at the current position without
leaving the deck. C searches from each starting position in breadth-first
order. Blade works backward from rank zero, finding all positions one
leap from the previous distance level. Both record the minimum leap
counts and the number of positions that can reach zero. The deck size
marks an unreachable goal.

The trade rows try one exchange with a card to the right. C counts
inversions by insertion sort after each exchange. Swapping an inverted
pair removes one inversion plus two for every intervening card ranked
between the pair. Blade counts those cards. For each left position both
record the greatest reduction and the first partner that achieves it,
using the position itself if no exchange helps. Both also record the
least number of inversions left after at most one exchange.

The end moves rows restrict the deck to ranks zero through each possible
upper rank. A move takes a card to the front or back. Untouched cards
must form an increasing sequence of consecutive ranks in the original
deck. C tries each first untouched rank and scans for successive ranks.
Blade finds the longest increasing run of positions in rank order. Both
record the minimum number of moves to sort each restricted deck and
the sum of these counts.

The floor of a window is its lowest rank. C extends each window one
card at a time and updates the best floor for that width. Blade finds
how far each card can extend in either direction before meeting a lower
rank. A floor attainable at one width also works for all shorter widths
that keep the card. Both record the highest floor for each width and
the sum of those floors.

In trick play the first half of the deck is our hand. The second half
sets the targets in order. Skip the middle card of an odd deck. Play the
lowest rank that beats the target, or discard the lowest rank if none
can win. C removes each play from a sorted hand. Blade searches a table
of available ranks above the target before falling back to the lowest
rank. Both record each play and the number of wins.

The arc rows pair the highest rank with the lowest, the next highest
with the next lowest and so on. An odd deck leaves one rank unpaired.
Two arcs cross if their endpoints alternate. C counts later openings
still unmatched when each arc closes. Blade maps positions to partners
and counts positions inside the arc with a partner beyond its end.
Both record the crossings at the earlier opening position, zeros at
all other positions and the total.

A riffle interleaves the two halves starting with the right half, which
gets the extra card if the deck size is odd. C shuffles the deck once
per round. Blade follows each card through all rounds and adds its rank
times its one-based position to each round's score. Both record one
score per round and the highest score after as many rounds as cards.

The balance rows split each prefix into two hands with scores as close
as possible. Each card scores its rank plus one. C tries assignments
recursively, starting with the lighter hand. If the remaining points
cannot close the gap, they all go to the lighter hand. Blade tracks
reachable scores in a bit set and selects the highest score at most
half the total. Five words suffice because the full deck scores at
most 528. Both record the minimum difference for each prefix and the
sum of these differences.

In the orbit rows each position points to the position numbered by its
rank. C follows the links from each start to find the distance to the
lowest position in that cycle. Blade visits starts in increasing order,
so each new cycle starts at its lowest position. Following the links
backward gives all distances in the cycle. Both record the distance
from each position and the maximum distance.

The knockout rows pair neighbors in each round. Higher ranks advance.
An unpaired card advances without a win. C builds the next round from
the winners. Blade finds the first opposing block that contains a
higher rank. Both record the round each card loses, zero for the
champion and the number of matches the champion wins.

Each card parks in the first free slot clockwise from its preferred
slot, starting there. For rank `r` and deck size `n` the preferred slot
is `(r*r + n - 1) % n`. C steps past occupied slots. Blade keeps the
next free slot for every starting point. Filling a slot redirects all
its starting points to the next vacancy. Both record each distance
and the longest distance.

A drop wave removes every card whose immediate left neighbor has a
higher rank at the start of the wave. C compacts the survivors after
each wave. Blade finds the nearest higher rank to the left. A card
falls one wave after the last card between them disappears. Without a
higher rank to its left, it survives. Both record each card's removal
wave, zero for survivors and the number of waves that remove cards.

The merge rows count comparisons for run widths 1, 2, 4, 8 and 16 and
record their sum. C merges sorted runs until one side runs out, then
copies the rest without comparisons. Blade leaves both runs unsorted.
The smaller of their two maxima is the last card taken by comparison,
so the count is the number of cards at or below that rank.

The fold rows reverse each nonempty prefix of the original deck and
sum the distances between ranks and their new positions. C computes
each sum directly. In Blade, extending the prefix shifts each previously
reversed card one slot right. A histogram of original position plus
rank counts how many of those cards have already reached or passed
their sorted positions. Their distances grow by one. The others shrink
by one. Both record all sums and the shortest length attaining the
minimum.

In the round-robin rows each card needs its rank plus one ticks of
service. C gives each unfinished card a tick per pass in deck order.
Blade computes the work before a card's final pass from the deck size
and rank. Only earlier cards with higher ranks still take a turn ahead
of it on that pass. Both record completion times in deck order and
their sum weighted by one-based position.

The [pulse suites](pulses.blade) use 64 binary signals per row. The
first four are all zeros, all ones and the two alternating patterns.
For the remaining seeds, a bit is set when its intensity from 0 to 15
is below the row's level. Blade evaluates a quadratic at each position.
C advances the same sequence by first and second differences. Both
include the input bits in the checksum before the results. In masks,
bit zero represents the first position.

The pairs rows count ordered pairs of set bits by clockwise distance,
including self-pairs at distance zero. C groups pairs by distance.
Blade compares two parts of a circular shift with the original signal.
Both record the counts and the sum of their squares.

The gaps rows measure the shortest distance around the ring to any set
bit. With no set bits, every distance equals the signal length. C starts
a breadth-first search at all set bits. Blade scans in both directions
using the first and last set bits to handle the seam. Both record all
distances, their maximum and a mask of positions at that maximum.

The grouping rows move all set bits into a contiguous block on a line.
C adds the number of bits that must cross each boundary. Blade counts
how many zeros precede each set bit. Moving the target block one place
right adds one swap for each count at or below the old start and saves
one for each larger count. Both record the cost at each possible start,
the minimum and its first start. An empty block fits at every boundary.

The edits rows turn each nonempty prefix into zeros followed by ones.
Either part can be empty. C compares extending the best solutions by a
one with changing the whole prefix to zeros. Blade minimizes the number
of ones minus zeros before a cut, then adds the total zeros in the
prefix. Both record the fewest flips and the number of optimal cuts.

A tap toggles a full window on a line. For each width, scan from left
to right and tap at every remaining one where the window fits. No
later tap can clear that position. C tracks when each toggle expires.
Blade toggles the packed window directly. Both record the mask of tap
starts and the mask of bits left on.

The subsequence rows count selections of positions whose bits alternate.
For each length, both record the counts ending in zero and in one.
C extends shorter selections as bits arrive. Blade scans by length,
keeping counts at each ending position and summing earlier endings
with the opposite bit.

In the vote rows each bit takes the majority of itself and its two
neighbors on a ring. C recomputes all votes each round. Blade tracks
which bits change. A bit that matches a neighbor stays fixed, so only
changing bits with two changing neighbors flip again. For a signal of
`n` bits, both record the mask after each of `n` rounds, then the last
round with a change or zero for an initially stable signal.

A balanced interval contains equal numbers of zeros and ones. At each
position C scans backward for every balanced interval ending there.
Blade counts earlier prefixes with the same excess of ones over zeros.
Both record the count and longest length at each position, then the
first position with the greatest length, or zero if none balance.

The fill rows spread light to both neighbors at each step. C rotates a
bit mask in each direction and takes the union with the original mask.
Blade groups the dark gaps by length. Each step removes up to two dark
sites per gap. When the ring has both light and dark sites, the number of
remaining gaps equals the number of lit runs. Both record the lit
population and run count before each step. A full ring counts as one
run.

The packing rows select as many set bits as possible without selecting
neighbors on a line. C compares taking and skipping the last position,
adding the counts on ties. Blade treats runs of ones independently.
An odd run has one largest selection. A run of length 2k has k + 1
ways to select k bits. Both record the best size and number of choices
for every nonempty prefix, counting the empty selection once.

The bands rows group nonempty intervals by how many ones they contain.
C extends each interval one bit at a time. Blade groups prefix lengths
by the number of ones seen so far. Pairing groups k apart gives all
intervals containing k ones. Within one group of m consecutive prefix
lengths, the sum of distances is (m³ − m) / 6. Both record the interval
count and total length for each k from zero to the number of ones.

The rank rows compare rotations starting at every position. C scans
backward over two laps for each relative offset, remembering which bit
wins at the next mismatch. Blade compares packed words with the first
bit in the most significant position. Both record how many rotations
are strictly smaller and how many are equal, including the rotation
itself.

In the queue rows a one adds a request and a zero serves the oldest
pending request. C keeps a FIFO. Blade lists arrival and service times
separately. The greatest excess of earlier service slots over arrivals
counts the slots that went unused before each arrival. Skipping those
slots gives the service time by rank. Both record waits in arrival
order, using the signal length for requests still pending, then the
peak queue length and the total number of unused slots.

The mirror rows find all palindromes ending at each position. C expands
outward from each bit and each gap between bits. Blade scans possible
starts from left to right so it can still read whether the enclosed
interval was a palindrome one step earlier. Both record the count and
the longest length at every position.

The cover rows start with the number of set bits on a ring. For each
positive target up to that number, both record the shortest arc that
covers the target and the number of starts that attain it. C grows an
arc from each position. A shortest arc must start and end on set bits,
so Blade compares spans between set bits listed over two laps.

The bracket rows read ones as opening brackets and zeros as closing
brackets. For each prefix they count nonempty, properly nested suffixes
and record the length of the longest, or zero if none qualify. C scans
backward until an opener lacks a closer. At each close, Blade looks
just before the preceding valid suffix for a matching opener. It then
includes any valid suffix that ends immediately before that opener.

The path rows start before the first bit. Each jump advances one to
three positions and costs one plus the landing bit. Both record the
least cost and the number of cheapest paths to each position. C keeps
only the best paths to each landing. Blade counts paths by total cost
and finds the first nonzero count. No optimum costs more than 22 since
every position is reachable in at most eleven jumps.

The rain rows trace a terrain profile from a starting point, uphill one
unit for a one and downhill one unit for a zero. Each step records the
volume of water the profile can hold so far. C works inward from both
ends of each prefix, advancing the lower wall. Blade keeps a stack of
walls in nonincreasing height order. A new rise fills a layer above each
lower wall it removes if another wall still encloses that layer.

The word rows record two counts at each length: distinct contiguous
words and words that occur just once. C inserts suffixes in a binary
trie and counts visits to each node. Blade compares pairs of suffixes
from the end of the signal. A word is new if its length exceeds every
match with an earlier suffix. It occurs once if it also exceeds every
match with a later suffix.

In the traffic rows a one is a car and a zero is a space. Each round
moves every car with a space immediately ahead one step right. C swaps
all such pairs in parallel. Blade visits spaces from left to right.
A space to the right of any cars needs one round per car it passes and
must finish at least one round after the preceding space. The larger
bound gives its last move. Both record that round for each space, or
zero if it never moves, then total swaps and rounds with movement.

The hold rows measure load as the number of ones among the current bit
and up to four preceding bits. For each window width both record the
highest minimum load and the number of windows attaining it. C keeps a
deque of candidate minima for each width. Blade tries each load threshold
from zero to five. A qualifying run ending at a position contributes one
window for every width up to the length of the run.

The unique rows count distinct nonempty subsequences of each prefix
and sum their lengths. Different selections of positions that spell
the same word count once. C builds only the earliest embedding of each
word by extending to the first available copy of each bit. Blade groups
words by their last bit. Appending the current bit to every previous
word, including the empty word, replaces the group ending in that bit.

The run rows specify an exact number of maximal constant runs, from one
to the signal length. Both record the fewest bit flips needed and how
many distinct signals attain that minimum. C tries every start of the
last run. Blade appends one target bit at a time, comparing the cost of
extending a run with the cost of starting one. Ties add the counts.

The permutation rows read a zero as a rise and a one as a fall. For
each nonempty prefix of length k, both count permutations of k + 1
items with exactly those comparisons, modulo 2⁶⁴. Blade groups the
permutations by final rank and sums the eligible ranks for each new
item. C splits at each required fall, chooses which items come before
it and puts the rest in increasing order. It subtracts the arrangements
where the join rises instead.

The source rows treat each observed bit as the OR of two adjacent
source bits. For each length k both sum the number of possible sources
of length k + 1 over all observed intervals of length k. C extends
sources by their last bit. Blade splits at observed zeros, which force
both source bits to zero. A run of r ones forbids adjacent source zeros.
With zero, one or two endpoints forced to zero, the counts are the
Fibonacci numbers at indices r + 3, r + 1 and r − 1, starting with
F(0) = 0 and F(1) = 1.

The period rows find the smallest shift that agrees with each prefix
where the copies overlap. The full prefix length is always a valid
shift. Each smaller positive shift corresponds to a nonempty proper
border, a prefix that is also a suffix. C compares packed bit ranges.
Blade maintains a two-way transition table for the longest border and
counts shorter borders through its chain of suffixes.

The reserve rows start at each position on a ring and travel one lap.
A one adds two units of fuel and a zero consumes one. Both record the
least starting fuel that avoids a deficit and the first time the tank
is empty, including time zero. C adds one unit whenever the tank would
run dry and records the last such step. Blade compares the lowest fuel
levels before and after wrapping, preferring the earlier minimum.

The flips rows invert exactly one nonempty interval in each prefix.
Both record the maximum resulting number of ones and the number of
intervals that achieve it. C tries every left endpoint when a bit
arrives. Blade extends the best suffix or starts a new one, keeping
both choices when the old suffix has zero gain.

The chains rows tile each prefix with single bits and dominoes that
cover two different adjacent bits. Both count tilings and sum the
number of dominoes across them. Blade considers which tile ends the
prefix. C factors the signal at equal neighbors. In an alternating
chain of length m, a tiling with d dominoes chooses their positions
among m − d tiles.

The islands rows remove one position at a time from the original
signal and join the remaining parts. Both report the longest run of
ones and the number of runs of ones, both zero if none remain. C skips
the deleted bit during a scan. Blade combines prefix and suffix summaries,
merging the two boundary runs when both touch the deletion.

The levels rows follow a walk from height zero, going up one for each
one and down one for each zero. After each step both sum absolute height
differences over unordered pairs of visits, including the initial visit,
and count pairs at equal heights. C sums step differences on intervals.
Blade tracks visits below the current height. Moving one level changes
the distance to each previous visit by exactly one in either direction.

The medians rows choose a depot in each prefix to minimize the sum of
its distances to the set bits. Both record the minimum cost and the
number of optimal positions. With no set bits every position costs
zero. C updates the cost at each candidate. Blade stores set positions
in order. The two middle positions bound the optimal range. Adding a
new rightmost site increases the cost by its distance from the old
upper median, which remains optimal.

The reverse rows count distinct results of reversing one nonempty
interval in each prefix and sum their shortest reversal lengths.
Reversing one bit gives the unchanged prefix at cost one. C reverses
packed intervals and stores the shortest length for each mask of
changed sites. Matching ends can be stripped from any reversal. For
each changed result, the first and last changes uniquely identify the
shortest interval. Blade counts pairs of different bits and uses sums
of earlier positions to compute the total length.

The vanish rows erase equal neighbors in pairs. For each prefix both
count nonempty suffixes that disappear completely and report the
longest such length, or zero if none disappear. C reduces suffixes on a stack.
Blade walks one step per bit, reversing the meaning of zero and one
at each step. Erasing an equal pair preserves displacement and any
nonempty reduced string alternates, so only an empty reduction has
zero displacement. Each return to a position identifies a suffix.

The bursts rows split each prefix into pieces with an odd number of
set bits. Both count partitions and sum their piece counts. C tries
all final pieces. Blade updates only at set bits. The last two set bits
can extend the same piece of a shorter partition. Otherwise the final
piece contains only the last set bit, and each cut between the two
set bits adds one piece to a partition through the penultimate bit.

The towers rows read the last five bits as a height, padding on the
left with zeros and putting the newest bit at the low end. Two towers
see each other if no intervening tower exceeds the lower endpoint.
Both count earlier towers visible from each position and how many of
those have equal height. C scans the skyline backwards. Blade keeps a
decreasing stack of height groups. A new tower sees all groups it
removes and the nearest tower of the first taller group, if any.

The spray rows cover each prefix with the fewest nozzles. Every site
has a nozzle that covers itself. At a set bit it also covers up to two
sites on either side. Nozzles anywhere in the signal are available,
even beyond the prefix. C tries each nozzle covering the final site
and looks up the cost of covering the remaining prefix. Blade picks
the nozzle reaching farthest right from the first uncovered site.
Replacing any other nozzle covering that site preserves coverage.

The parts rows cut each prefix into blocks with exactly one set bit
apiece. Both count partitions and sum all internal cut positions,
measured in bits from the start. C chooses one cut independently in
each gap between consecutive ones. Blade accumulates possible final
cuts and commits them at the next one. A prefix of zeros has no valid
partition.

The distance rows compare every unordered pair of windows of the same
width, including overlapping windows. For each width both record the
total number of mismatches and the sum of their one-based positions
within the windows. C compares pairs by XOR. Blade visits one column
at a time and multiplies the number of ones by the number of zeros.

The lanes rows assign each arriving bit to a lane whose bits must
alternate. C uses the first compatible lane or opens another. Both
record how many lanes start with zero and how many start with one after
each arrival. Each lane starting with one can account for at most one
excess one, and a lane starting with zero cannot contribute any. Blade
tracks the greatest excess of each bit so far. The two bounds are tight
because a new lane opens only when all lanes end in the arriving bit.

The missing rows find the shortest binary words that do not occur as
subsequences of each prefix. Both report their length and count. C counts
distinct subsequences by length until the count falls short of all binary
words of that length. Blade groups missing words by their final bit. When
that bit arrives, a word in its group is missing exactly when the part
before its final bit was missing before the arrival.

The residue rows interpret suffixes of each prefix as binary integers,
most significant bit first. Leading zeros count toward the length. Both
report how many nonempty suffixes are divisible by seven and the length
of the longest one, or zero if none qualify. C prepends bits to build
each suffix. Blade divides each prefix value by two modulo seven once
per bit of its length. Two normalized values agree exactly when the
intervening bits represent a multiple of seven. The first matching
prefix gives the longest suffix.

The cycles rows stably sort each prefix with zeros first. Equal bits
retain their original order. C sorts position labels and counts the
swaps needed to restore each cycle of labels to its original order.
Blade calculates destinations from the ranks of the two bits and joins
positions into connected components. A cycle of size k needs k − 1
swaps. Both record the minimum total swaps and the largest cycle size.

The walls rows build a histogram. Each bar's height is the length of
the run of ones ending there. For each prefix both record the largest
rectangle area and the number of intervals attaining it. C maintains
the shortest bar as it extends each interval to the left. Blade counts
longest runs. Within a run of `r` ones the best rectangle of width `w`
has area `w * (r + 1 - w)`. The nearest integers to `(r + 1) / 2` give
the best widths. If all bars are zero, every nonempty interval ties.

The triples rows find equally spaced bits that spell 010 or 101. For
each center both record a mask of qualifying spacings, with spacing
one at bit zero, then the number of triples. C tries endpoints at even
distances. Blade aligns the reversed left side with the right side so
that one bit in each mask describes the same distance from the center.
It checks both endpoints at every spacing with bitwise operations.

The weave rows turn each prefix into alternating bits by swapping
neighbors. Both record the fewest swaps and the number of optimal
targets, or two zeros if neither target fits. C fills each position
with the nearest available copy of the required bit. Blade adds the
distances from successive ones to their target positions. Ones never
need to pass each other, and each useful swap moves one of them by one.

The halves rows read each prefix as a binary integer, high bit first.
While it exceeds one, halve it if even or add one if odd. Both record
the number of steps and the number of additions. C performs the steps.
Blade counts significant bits, ones and trailing zeros. Powers of two
need only halvings. Otherwise the lowest one starts a carry that needs
one further addition per zero above it. The final carry adds a bit, so
the number of halvings equals the original significant width.

The breaks rows find the fewest flips needed in each prefix to limit
all constant runs to two bits, then to three. C tracks minimum costs by
last bit and run length. For a limit `k`, Blade counts disjoint groups
of `k + 1` in each input run. Each group needs a flip. Flip the last bit
of every group if the run has a remainder, or the penultimate bit of
every group otherwise. This meets the limit without changing either end
of the run, so neighboring runs can be treated independently.

The index rows rank each prefix among words of the same length and
number of ones, in lexicographic order with zero before one. Both record
the zero-based rank and the number of words. C counts smaller and larger
words at every population as each bit arrives. Blade partitions the
remaining candidates by next bit. The fraction starting with zero is
the fraction of remaining positions that must be zero. A one skips that
whole group in the ranking.

The C references for public keys, protocols, tokens, framed AEAD and the
cryptographic rows in the boundary suites use OpenSSL. The `pk_crypto`
Ed25519 rows and AEAD stream exclude setup. The message suite includes
Ed25519 key setup, signing and verification in each signature operation.
All keys are public fixtures. The C Noise driver caches static key objects
across iterations. Blade initializes each session from raw key bytes.
The standalone crypto references assume whole blocks and are not
constant-time. Do not use these benchmarks for secrets.
