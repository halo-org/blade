#define _POSIX_C_SOURCE 200809L
#include "reference.h"
#include "../timer.h"
#include <inttypes.h>

/* Keep the same boundaries, iteration counts, sampling and units as the
   verified executables. Each row includes the checksum fold in its timing. */
void emit_sample(const char *name, uint64_t units, uint64_t elapsed,
                 uint64_t hash, uint64_t expected) {
    check(elapsed > 0, "non-positive interval");
    if (hash != expected) {
        fprintf(stderr, "%s: got %#" PRIx64 ", expected %#" PRIx64 "\n", name, hash, expected);
        exit(1);
    }
    printf("%s 0x%" PRIx64 " %" PRIu64 " %" PRIu64 "\n", name, hash, elapsed, units);
}

void measure(const char *name, uint64_t units, uint64_t start,
             uint64_t hash, uint64_t expected) {
    uint64_t end = now_ns();
    check(end > start, "non-positive interval");
    emit_sample(name, units, end - start, hash, expected);
}

static void parsers(void) {
    static const uint8_t row[] = "2025-07-12T10:15:23Z,34151,\"South East, Washington\","
                                 "\"Read \"\"latest\"\" edition\",plan-yearly\r\n";
    uint8_t data[128];
    uint64_t h = 1, start = now_ns();
    for (size_t i = 0; i < 8192; ++i) {
        size_t pos = 0;
        for (int j = 0; j < 5; ++j) {
            size_t written;
            size_t n = csv_field(row + pos, sizeof row - 1 - pos, data, &written, j == 4);
            check(n && written, "csv field");
            h = fold(h, written + data[i % written]);
            pos += n;
        }
        check(pos == sizeof row - 1, "csv consumption");
    }
    measure("csv", (sizeof row - 1)*8192, start, h, 0x23b3f1b88a29ed9c);

    static const uint8_t doc[] = "{\"id\":1701,\"ok\":true,\"name\":\"regional delivery\","
                                 "\"values\":[1,-2.3e4,0,null],"
                                 "\"tags\":{\"env\":\"dev\",\"port\":8080}}";
    h = 1;
    start = now_ns();
    for (size_t i = 0; i < 4096; ++i)
        check(json_events(doc, sizeof doc - 1, &h) == 22, "json events");
    measure("json", (sizeof doc - 1)*4096, start, h, 0x66cfb7c087afa001);

    uint8_t wire[520] = "$512\r\n";
    for (size_t i = 0; i < 512; ++i) wire[i+6] = 32 + i % 89;
    memcpy(wire + 518, "\r\n", 2);
    h = 1;
    start = now_ns();
    for (size_t i = 0; i < 2048; ++i) {
        size_t offset, bytes;
        size_t n = resp_bulk(wire, sizeof wire, &offset, &bytes);
        check(n == sizeof wire && bytes, "resp bulk string");
        h = fold(h, n + wire[offset + i % bytes]);
    }
    measure("resp", sizeof wire * 2048, start, h, 0x8c25358072b99549);

    for (int i = 0; i < 8; ++i) memcpy(wire + 49 + i*64, "\xe2\x82\xac", 3);
    h = 1;
    start = now_ns();
    for (size_t i = 0; i < 2048; ++i) {
        size_t n = scalar_count(wire + 6, 512);
        check(n != SIZE_MAX, "utf8 validation");
        h = fold(h, n + wire[6 + i % 512]);
    }
    measure("utf8", 512*2048, start, h, 0x538e537632fa4b49);
}

enum { block_size = 16384 };

static void sum(const char *name, sum_fn *f, const uint8_t *raw, uint64_t expected) {
    uint64_t h = 1, start = now_ns();
    for (size_t i = 0; i < 512; ++i) h = fold(h, f(raw, block_size - (i & 31)));
    measure(name, 512*block_size - 256*31, start, h, expected);
}

static void convert(const char *name, codec *f, const uint8_t *s, size_t n,
                    uint8_t *out, size_t size, uint64_t expected) {
    uint64_t h = 1, start = now_ns();
    for (size_t i = 0; i < 96; ++i) {
        check(f(s, n, out, size), name);
        h = fold(h, out[i*431 % size]);
    }
    measure(name, 96*n, start, h, expected);
}

static void crypto_encode(void) {
    uint8_t raw[block_size], out[block_size], wire[2*block_size];
    uint64_t seed = 1;
    for (size_t i = 0; i < 8192; ++i) {
        seed = 1664525 * seed + 1013904223;
        raw[i] = seed >> 16;
        raw[8192+i] = i & 63;
    }
    size_t n = 0;
    uint64_t h = 1, start = now_ns();
    for (size_t i = 0; i < 192; ++i) {
        n = pack(raw, sizeof raw, wire, sizeof wire);
        check(n != 0, "lz77 pack");
        h = fold(h, n + wire[i*131 % n]);
    }
    measure("lz77-pack", 192*block_size, start, h, 0x3eae5685e859e734);
    h = 1;
    start = now_ns();
    for (size_t i = 0; i < 512; ++i) {
        size_t size = unpack(wire, n, out, sizeof out);
        check(size == sizeof out, "lz77 unpack");
        h = fold(h, out[i*131 % size]);
    }
    measure("lz77-unpack", 512*block_size, start, h, 0x8f7b169f9e69def5);
    check(!memcmp(raw, out, sizeof raw), "lz77 round trip");
    sum("crc32", crc32_ieee, raw, 0xac72fd7209af6f81);
    sum("crc32c", crc32c, raw, 0x60e19ee5052b9f41);
    sum("adler32", adler32, raw, 0x636dbed61a1fe701);
    sum("fnv1a64", fnv1a64, raw, 0x1f4a8a1655dd7701);
    convert("hex-encode", hex_encode, raw, sizeof raw, wire, sizeof wire, 0x7ab6efd20bd4cb2c);
    convert("hex-decode", hex_decode, wire, sizeof wire, out, sizeof out, 0xb896b39bff8f7319);
    check(!memcmp(raw, out, sizeof raw), "hex round trip");
    convert("base64-encode", base64_encode, raw, sizeof raw, wire, 21848, 0x8b39126608ca1d8a);
    convert("base64-decode", base64_decode, wire, 21848, out, sizeof out, 0xb896b39bff8f7319);
    check(!memcmp(raw, out, sizeof raw), "base64 round trip");
}

static void crypto(void) {
    uint8_t data[block_size], cipher[block_size], tag[16], out[32], key[32] = {0}, nonce[12] = {0};
    uint64_t seed = 42;
    for (size_t i = 0; i < sizeof data; ++i) {
        seed = 1664525 * seed + 1013904223;
        data[i] = seed >> 24;
    }
    uint64_t h = 0, start = now_ns();
    for (int i = 0; i < 32; ++i) {
        data[0] = i;
        sha256_bytes(data, sizeof data, out);
        h = fold(h, out[i]);
    }
    measure("sha256", 32*block_size, start, h, 0xe61f45c7af40637a);
    h = 0;
    start = now_ns();
    for (int i = 0; i < 32; ++i) {
        data[0] = i;
        blake2s(key, data, sizeof data, out);
        h = fold(h, out[i]);
    }
    measure("blake2s", 32*block_size, start, h, 0x1c2068582d49b50e);
    h = 0;
    start = now_ns();
    for (int i = 0; i < 32; ++i) {
        nonce[0] = i + 32;
        chacha20(key, nonce, data, sizeof data, cipher);
        h = fold(h, cipher[i*511]);
    }
    measure("chacha20", 32*block_size, start, h, 0x6b511a4784e2d141);
    h = 0;
    start = now_ns();
    for (int i = 0; i < 32; ++i) {
        nonce[0] = i;
        seal(key, nonce, data, sizeof data, cipher, tag);
        h = fold(h, tag[i & 15]);
    }
    measure("chacha20-poly1305", 32*block_size, start, h, 0x75ca60b37e35061);
}

int main(void) {
    init_tables();
    test_kernels();
    parsers();
    crypto_encode();
    crypto();
    bench_wire();
    bench_collections();
    bench_public();
    bench_protocols();
    bench_suite();
    bench_streams();
    bench_state();
    bench_access();
    bench_boundaries();
    bench_blocks();
    bench_messages();
    bench_profiles();
    bench_exchange();
    bench_pressure();
    bench_elections();
    bench_sessions();
    bench_numbers();
    bench_draws();
    bench_sequences();
    bench_octets();
    bench_buffers();
    bench_fields();
    bench_paths();
    bench_indices();
    bench_dispatch();
    bench_subnets();
    bench_queues();
    bench_records();
    bench_lzblocks();
    bench_respout();
    bench_h2out();
    bench_socketout();
    bench_journals();
    bench_branches();
    bench_alarms();
    bench_names();
    bench_addresses();
    bench_prefixes();
    bench_markup();
    bench_pages();
    bench_atoms();
    bench_settings();
    bench_derivations();
    bench_emission();
    bench_ports();
    bench_hostdata();
    bench_cborout();
    bench_snapshots();
    bench_probes();
    bench_spans();
    bench_readings();
    bench_partitions();
    bench_pumps();
    bench_replies();
    bench_prefaces();
    bench_csvrows();
    bench_respin();
    bench_vacancies();
    bench_rangefills();
    bench_renewals();
    bench_pointers();
    bench_backrefs();
    bench_continuations();
    bench_scalarwalk();
    bench_recode();
    bench_ranks();
    bench_refills();
    bench_duplex();
    bench_requests();
    bench_mapkeys();
    bench_resends();
    bench_drains();
    bench_splitcrc();
    bench_segments();
    bench_intersect();
    bench_overlays();
    bench_ballots();
    bench_closings();
    bench_jsoncuts();
    bench_credits();
    bench_wraptrace();
    bench_turns();
    bench_streamio();
    bench_labelcase();
    bench_linkports();
    bench_debits();
    bench_muxfaults();
    bench_encpads();
    bench_widekeys();
    bench_treeupdates();
    bench_deadlines();
    bench_v6format();
    bench_querybytes();
    bench_adlercuts();
    bench_keyblocks();
    bench_logtails();
    bench_srvwindows();
    bench_pageorder();
    bench_nestcuts();
    bench_dnsheads();
    bench_dotquads();
    bench_slidemoves();
    bench_fileviews();
    bench_zipweights();
    bench_objectkeys();
    bench_argviews();
    bench_clocksteps();
    bench_fusedmaps();
    bench_hexfields();
    bench_utfstrides();
    bench_configout();
    bench_byteorder();
    bench_signedcuts();
    bench_ringrelay();
    bench_sxoffsets();
    bench_intties();
    bench_drawlimits();
    bench_leasehits();
    bench_activetags();
    bench_timejoins();
    bench_ticketmoves();
    bench_runpairs();
    bench_lineitems();
    bench_sweepends();
    bench_livekeys();
    bench_bytestuff();
    bench_pathstack();
    bench_wraplines();
    bench_schedslots();
    bench_beacons();
    bench_medians();
    bench_frontkeys();
    bench_deltapack();
    bench_reachsets();
    bench_jobpaths();
    bench_rimwalk();
    bench_bagvalues();
    bench_rectcover();
    bench_skyline();
    bench_minkeys();
    bench_borders();
    bench_rises();
    bench_catchment();
    bench_triads();
    bench_islands();
    bench_mirrors();
    bench_alltokens();
    bench_heatwait();
    bench_bracketmap();
    bench_squaremap();
    bench_paircost();
    bench_sharedruns();
    bench_hopcount();
    bench_dialgaps();
    bench_sumspans();
    bench_gridways();
    bench_ringlife();
    bench_movefront();
    bench_zigrows();
    bench_teamgap();
    bench_linecover();
    bench_pricebars();
    bench_boxblurs();
    bench_quadloops();
    bench_commonseq();
    bench_swappairs();
    bench_spinloads();
    bench_editrows();
    bench_shoremap();
    bench_palparts();
    bench_ropejoins();
    bench_nextkeys();
    bench_majorities();
    bench_fuelstarts();
    bench_lightmap();
    bench_codeways();
    bench_wirecost();
    bench_coinmiss();
    bench_elbows();
    bench_toleruns();
    bench_seamcost();
    bench_ringpicks();
    bench_orbitlens();
    bench_boatloads();
    bench_bookslots();
    bench_tileways();
    bench_wildhits();
    bench_stockfees();
    bench_onebreak();
    bench_turnruns();
    bench_triswap();
    bench_burstlast();
    bench_cutnodes();
    bench_freshspan();
    bench_shortjobs();
    bench_townhall();
    bench_rectpins();
    bench_queenview();
    bench_rowcover();
    bench_hillpaths();
    bench_drybasins();
    bench_treedists();
    bench_treeguests();
    bench_leafcode();
    bench_subshades();
    bench_gatewalk();
    bench_treecover();
    bench_shorttags();
    bench_spellways();
    bench_gramcost();
    bench_tandems();
    bench_blockerase();
    bench_wordranks();
    bench_boxloads();
    bench_jumpcost();
    bench_endpicks();
    bench_candyrows();
    bench_changebags();
    bench_firstbloom();
    bench_peelpoints();
    bench_farwalk();
    bench_midpairs();
    bench_halftri();
    bench_trimarea();
    bench_skipstop();
    bench_deckalign();
    bench_deckruns();
    bench_cardblocks();
    bench_flipdeck();
    bench_gapjoins();
    bench_sightlines();
    bench_rollcost();
    bench_rangetree();
    bench_swapsort();
    bench_sortcuts();
    bench_ranktrios();
    bench_drawring();
    bench_bubblework();
    bench_stackdeal();
    bench_cardmex();
    bench_rankleaps();
    bench_tradegain();
    bench_deckends();
    bench_deckfloor();
    bench_trickplay();
    bench_pairarcs();
    bench_rankriffle();
    bench_deckbalance();
    bench_deckorbit();
    bench_knockout();
    bench_deckpark();
    bench_dropwave();
    bench_deckmerge();
    bench_rankfold();
    bench_rankwait();
    bench_pulsepairs();
    bench_pulsegaps();
    bench_pulsegroup();
    bench_pulseedits();
    bench_pulsetaps();
    bench_pulseways();
    bench_pulsevote();
    bench_pulsebalance();
    bench_pulsefill();
    bench_pulsepack();
    bench_pulsebands();
    bench_pulseranks();
    bench_pulsequeue();
    bench_pulsemirror();
    bench_pulsecover();
    bench_pulsebrackets();
    bench_pulsepaths();
    bench_pulserain();
    bench_pulsewords();
    bench_pulsetraffic();
    bench_pulseholds();
    bench_pulseunique();
    bench_pulseruns();
    bench_pulseperms();
    bench_pulsesource();
    bench_pulseperiods();
    bench_pulsereserve();
    bench_pulseflips();
    bench_pulsechains();
    bench_pulseislands();
    bench_pulselevels();
    bench_pulsemedians();
    bench_pulsereverse();
    bench_pulsevanish();
    bench_pulsebursts();
    bench_pulsetowers();
    bench_pulsespray();
    bench_pulseparts();
    bench_pulsedistance();
    bench_pulselanes();
    bench_pulsemissing();
    bench_pulseresidue();
    bench_pulsecycles();
    bench_pulsewalls();
    bench_pulsetriples();
    bench_pulseweave();
    bench_pulsehalves();
    bench_pulsebreaks();
    bench_pulseindex();
    return fflush(stdout) != 0;
}
