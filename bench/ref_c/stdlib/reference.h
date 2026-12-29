#ifndef BLADE_REF_STDLIB_H
#define BLADE_REF_STDLIB_H

#include "../bench.h"

/* The driver calls these across translation units. Even on constant input,
   each iteration must parse the data or write the full output buffer. */
size_t csv_field(const uint8_t *s, size_t n, uint8_t out[128], size_t *written, int row);
size_t json_events(const uint8_t *s, size_t n, uint64_t *hash);
size_t resp_bulk(const uint8_t *s, size_t n, size_t *start, size_t *bytes);
size_t scalar_count(const uint8_t *s, size_t n);

size_t pack(const uint8_t *s, size_t n, uint8_t *out, size_t capacity);
size_t unpack(const uint8_t *s, size_t n, uint8_t *out, size_t capacity);
void init_tables(void);
void test_kernels(void);
void measure(const char *name, uint64_t units, uint64_t start, uint64_t hash, uint64_t expected);
void emit_sample(const char *name, uint64_t units, uint64_t elapsed,
                 uint64_t hash, uint64_t expected);
void bench_wire(void);
void bench_collections(void);
void bench_public(void);
void bench_protocols(void);
void bench_suite(void);
void bench_streams(void);
void bench_state(void);
void bench_access(void);
void bench_boundaries(void);
void bench_blocks(void);
void bench_messages(void);
void bench_sessions(void);
void bench_elections(void);
void bench_pressure(void);
void bench_exchange(void);
void bench_profiles(void);
void bench_numbers(void);
void bench_draws(void);
void bench_sequences(void);
void bench_octets(void);
void bench_buffers(void);
void bench_fields(void);
void bench_paths(void);
void bench_indices(void);
void bench_dispatch(void);
void bench_subnets(void);
void bench_queues(void);
void bench_records(void);
void bench_lzblocks(void);
void bench_respout(void);
void bench_h2out(void);
void bench_socketout(void);
void bench_journals(void);
void bench_branches(void);
void bench_alarms(void);
void bench_names(void);
void bench_addresses(void);
void bench_prefixes(void);
void bench_markup(void);
void bench_pages(void);
void bench_atoms(void);
void bench_settings(void);
void bench_derivations(void);
void bench_emission(void);
void bench_ports(void);
void bench_hostdata(void);
void bench_cborout(void);
void bench_snapshots(void);
void bench_probes(void);
void bench_spans(void);
void bench_readings(void);
void bench_partitions(void);
void bench_pumps(void);
void bench_replies(void);
void bench_prefaces(void);
void bench_csvrows(void);
void bench_respin(void);
void bench_vacancies(void);
void bench_rangefills(void);
void bench_renewals(void);
void bench_pointers(void);
void bench_backrefs(void);
void bench_continuations(void);
void bench_scalarwalk(void);
void bench_recode(void);
void bench_ranks(void);
void bench_refills(void);
void bench_duplex(void);
void bench_requests(void);
void bench_mapkeys(void);
void bench_resends(void);
void bench_drains(void);
void bench_splitcrc(void);
void bench_segments(void);
void bench_intersect(void);
void bench_overlays(void);
void bench_ballots(void);
void bench_closings(void);
void bench_jsoncuts(void);
void bench_credits(void);
void bench_wraptrace(void);
void bench_turns(void);
void bench_streamio(void);
void bench_labelcase(void);
void bench_linkports(void);
void bench_debits(void);
void bench_muxfaults(void);
void bench_encpads(void);
void bench_widekeys(void);
void bench_treeupdates(void);
void bench_deadlines(void);
void bench_v6format(void);
void bench_querybytes(void);
void bench_adlercuts(void);
void bench_keyblocks(void);
void bench_logtails(void);
void bench_srvwindows(void);
void bench_pageorder(void);
void bench_nestcuts(void);
void bench_dnsheads(void);
void bench_dotquads(void);
void bench_slidemoves(void);
void bench_fileviews(void);
void bench_zipweights(void);
void bench_objectkeys(void);
void bench_argviews(void);
void bench_clocksteps(void);
void bench_fusedmaps(void);
void bench_hexfields(void);
void bench_utfstrides(void);
void bench_configout(void);
void bench_byteorder(void);
void bench_signedcuts(void);
void bench_ringrelay(void);
void bench_sxoffsets(void);
void bench_intties(void);
void bench_drawlimits(void);
void bench_leasehits(void);
void bench_activetags(void);
void bench_timejoins(void);
void bench_ticketmoves(void);
void bench_runpairs(void);
void bench_lineitems(void);
uint32_t crc32c_update(uint32_t state, const uint8_t *s, size_t n);
uint32_t adler_update(uint32_t state, const uint8_t *s, size_t n);
void extract_expand(const uint8_t salt[32], const uint8_t *key, int n,
                    const uint8_t *info, int len, uint8_t *out, size_t size);
typedef uint64_t sum_fn(const uint8_t *s, size_t n);
sum_fn crc32_ieee, crc32c, adler32, fnv1a64;
typedef int codec(const uint8_t *s, size_t n, uint8_t *out, size_t size);
codec hex_encode, hex_decode, base64_encode, base64_decode;

void sha256_bytes(const uint8_t *s, size_t n, uint8_t out[32]);
void blake2s(const uint8_t key[32], const uint8_t *s, size_t n, uint8_t out[32]);
void chacha20(const uint8_t key[32], const uint8_t nonce[12], const uint8_t *s,
              size_t n, uint8_t *out);
void seal(const uint8_t key[32], const uint8_t nonce[12], const uint8_t *s,
          size_t n, uint8_t *out, uint8_t tag[16]);

#endif
