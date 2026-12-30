#include "reference.h"
#include "wire.h"
#include "exchange.h"
#include "collections.h"
#include "streams.h"
#include "state.h"
#include "numbers.h"
#include "draws.h"
#include "sequences.h"
#include "octets.h"
#include "buffers.h"
#include "fields.h"
#include "paths.h"
#include "indices.h"
#include "dispatch.h"
#include "subnets.h"
#include "queues.h"
#include "records.h"
#include "respout.h"
#include "h2out.h"
#include "socketout.h"
#include "journals.h"
#include "branches.h"
#include "alarms.h"
#include "names.h"
#include "addresses.h"
#include "prefixes.h"
#include "markup.h"
#include "atoms.h"
#include "settings.h"
#include "emission.h"
#include "ports.h"
#include "partitions.h"
#include "pumps.h"
#include "replies.h"
#include "prefaces.h"
#include "csvrows.h"
#include "respin.h"
#include "vacancies.h"
#include "rangefills.h"
#include "renewals.h"
#include "pointers.h"
#include "backrefs.h"
#include "continuations.h"
#include "adlercuts.h"
#include "keyblocks.h"
#include "logtails.h"
#include "srvwindows.h"
#include "pageorder.h"
#include "nestcuts.h"
#include "dnsheads.h"
#include "dotquads.h"
#include "slidemoves.h"
#include "fileviews.h"
#include "zipweights.h"
#include "objectkeys.h"
#include "argviews.h"
#include "clocksteps.h"
#include "fusedmaps.h"
#include "hexfields.h"
#include "utfstrides.h"
#include "configout.h"
#include "byteorder.h"
#include "signedcuts.h"
#include "ringrelay.h"
#include "sxoffsets.h"
#include "intties.h"
#include "drawlimits.h"
#include "leasehits.h"
#include "activetags.h"
#include "timejoins.h"
#include "ticketmoves.h"
#include "runpairs.h"
#include "lineitems.h"
#include "sweepends.h"
#include "livekeys.h"
#include "bytestuff.h"
#include "pathstack.h"
#include "wraplines.h"
#include "schedslots.h"
#include "beacons.h"
#include "medians.h"
#include "frontkeys.h"
#include "deltapack.h"
#include "reachsets.h"
#include "jobpaths.h"
#include "rimwalk.h"
#include "bagvalues.h"
#include "rectcover.h"
#include "skyline.h"
#include "minkeys.h"
#include "borders.h"
#include "rises.h"
#include "catchment.h"
#include "triads.h"
#include "islands.h"
#include "mirrors.h"
#include "alltokens.h"
#include "heatwait.h"
#include "bracketmap.h"
#include "squaremap.h"
#include "paircost.h"
#include "sharedruns.h"
#include "hopcount.h"
#include "dialgaps.h"
#include "sumspans.h"
#include "gridways.h"
#include "ringlife.h"
#include "movefront.h"
#include "zigrows.h"
#include "teamgap.h"
#include "linecover.h"
#include "pricebars.h"
#include "boxblurs.h"
#include "quadloops.h"
#include "commonseq.h"
#include "swappairs.h"
#include "spinloads.h"
#include "editrows.h"
#include "shoremap.h"
#include "palparts.h"
#include "ropejoins.h"
#include "nextkeys.h"
#include "majorities.h"
#include "fuelstarts.h"
#include "lightmap.h"
#include "codeways.h"
#include "wirecost.h"
#include "coinmiss.h"
#include "elbows.h"
#include "toleruns.h"
#include "seamcost.h"
#include "ringpicks.h"
#include "orbitlens.h"
#include "boatloads.h"
#include "bookslots.h"
#include "tileways.h"
#include "wildhits.h"
#include "stockfees.h"
#include "onebreak.h"
#include "turnruns.h"
#include "triswap.h"
#include "burstlast.h"
#include "cutnodes.h"
#include "freshspan.h"
#include "shortjobs.h"
#include "townhall.h"
#include "rectpins.h"
#include "queenview.h"
#include "rowcover.h"
#include "hillpaths.h"
#include "drybasins.h"
#include "treedists.h"
#include "treeguests.h"
#include "leafcode.h"
#include "subshades.h"
#include "gatewalk.h"
#include "treecover.h"
#include "shorttags.h"
#include "spellways.h"
#include "gramcost.h"
#include "tandems.h"
#include "blockerase.h"
#include "wordranks.h"
#include "boxloads.h"
#include "jumpcost.h"
#include "endpicks.h"
#include "candyrows.h"
#include "changebags.h"
#include "firstbloom.h"
#include "peelpoints.h"
#include "farwalk.h"
#include "midpairs.h"
#include "halftri.h"
#include "trimarea.h"
#include "skipstop.h"
#include "deckalign.h"
#include "deckruns.h"
#include "cardblocks.h"
#include "flipdeck.h"
#include "gapjoins.h"
#include "sightlines.h"
#include "rollcost.h"
#include "rangetree.h"
#include "swapsort.h"
#include "sortcuts.h"
#include "ranktrios.h"
#include "drawring.h"
#include "bubblework.h"
#include "stackdeal.h"
#include "cardmex.h"
#include "rankleaps.h"
#include "tradegain.h"
#include "deckends.h"
#include "deckfloor.h"
#include "trickplay.h"
#include "pairarcs.h"
#include "rankriffle.h"
#include "deckbalance.h"
#include "deckorbit.h"
#include "knockout.h"
#include "deckpark.h"
#include "dropwave.h"
#include "deckmerge.h"
#include "rankfold.h"
#include "rankwait.h"
#include "pulsepairs.h"
#include "pulsegaps.h"
#include "pulsegroup.h"
#include "pulseedits.h"
#include "pulsetaps.h"
#include "pulseways.h"
#include "pulsevote.h"
#include "pulsebalance.h"
#include "pulsefill.h"
#include "pulsepack.h"
#include "pulsebands.h"
#include "pulseranks.h"
#include "pulsequeue.h"
#include "pulsemirror.h"
#include "pulsecover.h"
#include "pulsebrackets.h"
#include "pulsepaths.h"
#include "pulserain.h"
#include "pulsewords.h"
#include "pulsetraffic.h"
#include "pulseholds.h"
#include "pulseunique.h"
#include "pulseruns.h"
#include "pulseperms.h"
#include "pulsesource.h"
#include "pulseperiods.h"
#include "pulsereserve.h"
#include "pulseflips.h"
#include "pulsechains.h"
#include "pulseislands.h"
#include "pulselevels.h"
#include "pulsemedians.h"
#include "pulsereverse.h"
#include "pulsevanish.h"
#include "pulsebursts.h"
#include "pulsetowers.h"
#include "pulsespray.h"
#include "pulseparts.h"
#include "pulsedistance.h"
#include "pulselanes.h"
#include "pulsemissing.h"
#include "pulseresidue.h"
#include "pulsecycles.h"
#include "pulsewalls.h"
#include "pulsetriples.h"
#include "pulseweave.h"
#include "pulsehalves.h"
#include "pulsebreaks.h"
#include "pulseindex.h"

#define TEXT(s) (const uint8_t *)(s), sizeof(s) - 1

static void parsers(void) {
    uint8_t out[128];
    size_t n, start;
    check(csv_field(TEXT("\"a\"\"b\","), out, &n, 0) == 7 && n == 3 && !memcmp(out, "a\"b", n),
          "csv escape");
    check(!csv_field(TEXT("\"a,b\r\n"), out, &n, 1), "csv missing closing quote");
    check(resp_bulk(TEXT("$3\r\na\0b\r\n"), &start, &n) == 9 && start == 4 && n == 3,
          "resp binary");
    check(!resp_bulk(TEXT("$2\r\na\r\n"), &start, &n), "resp short");
    check(!resp_bulk(TEXT("$1\r\na\n\n"), &start, &n), "resp delimiter");
    check(scalar_count(TEXT("\xc2\xa2\xf0\x90\x80\x80")) == 2, "utf8 scalars");
    check(scalar_count(TEXT("\xe0\x80\x80")) == SIZE_MAX, "utf8 overlong");
    check(scalar_count(TEXT("\xed\xa0\x80")) == SIZE_MAX, "utf8 surrogate");
    check(scalar_count(TEXT("\xf0\x90\x80")) == SIZE_MAX, "utf8 truncated");
    uint64_t h = 1;
    check(json_events(TEXT("[false,\"\\ud800\\udc00\"]"), &h) == 4, "json pair");
    check(!json_events(TEXT("{\"a\":1e+}"), &h), "json exponent");
    check(!json_events(TEXT("[1,]"), &h), "json comma");
    check(!json_events(TEXT("\"\\ud800\""), &h), "json unpaired surrogate");
}

static void codecs(void) {
    uint8_t packed[16], out[16];
    static const uint8_t repeated[] = {8, 0, 0, 'a', 131, 1, 0};
    check(pack(TEXT("aaaaaaaa"), packed, sizeof packed) == sizeof repeated &&
          !memcmp(packed, repeated, sizeof repeated), "lz77 overlap encoding");
    check(unpack(packed, sizeof repeated, out, sizeof out) == 8 && !memcmp(out, "aaaaaaaa", 8),
          "lz77 overlap decoding");
    check(!pack(TEXT("aaaaaaaa"), packed, sizeof repeated - 1), "lz77 no space");
    check(unpack(repeated, sizeof repeated - 1, out, sizeof out) == SIZE_MAX, "lz77 short");
    memcpy(packed, repeated, sizeof repeated);
    packed[5] = 0;
    check(unpack(packed, sizeof repeated, out, sizeof out) == SIZE_MAX, "lz77 zero gap");
    check(crc32_ieee(TEXT("123456789")) == 0xcbf43926, "crc32 vector");
    check(crc32c(TEXT("123456789")) == 0xe3069283, "crc32c vector");
    check(adler32(TEXT("123456789")) == 0x091e01de, "adler32 vector");
    check(fnv1a64(TEXT("hello")) == 0xa430d84680aabd0b, "fnv1a64 vector");
    check(!hex_decode(TEXT("AF"), out, 1) && out[0] == 0, "hex uppercase");
    check(base64_encode(TEXT("fo"), out, 4) && !memcmp(out, "Zm8=", 4), "base64 encoding");
    check(base64_decode(TEXT("Zm8="), out, 2) && !memcmp(out, "fo", 2), "base64 decoding");
    check(!base64_decode(TEXT("Zm9="), out, 2) && !(out[0] | out[1]), "base64 pad bits");
    check(!base64_decode(TEXT("Zg=A"), out, 1), "base64 padding");
}

static void crypto(void) {
    uint8_t msg[64], out[64], tag[16], expected[64];
    for (unsigned i = 0; i < 64; ++i) msg[i] = i;
    /* Ascending bytes from zero for the message, key and nonce.
       Cross-checked with hashlib and libsodium's IETF AEAD, AAD "test". */
    sha256_bytes(msg, sizeof msg, out);
    check(hex_decode(TEXT("fdeab9acf3710362bd2658cdc9a29e8f9c757fcf9811603a8c447cd1d9151108"),
                     expected, 32) && !memcmp(expected, out, 32), "sha256 vector");
    blake2s(msg, msg, sizeof msg, out);
    check(hex_decode(TEXT("8975b0577fd35566d750b362b0897a26c399136df07bababbde6203ff2954ed4"),
                     expected, 32) && !memcmp(expected, out, 32), "blake2s vector");
    seal(msg, msg, msg, sizeof msg, out, tag);
    check(hex_decode(TEXT("89fa0a032d12a347bf8a35f89410006cd961a0f44561bbaefe8e35de69ddb823"
                          "cca10ed0c23b97bf1f1b5cf349b9a10c4eb59b47c91d8eac2a81e33cac72a0e9"),
                     expected, 64) && !memcmp(expected, out, 64), "chacha20 vector");
    check(hex_decode(TEXT("bc0f12fb1adc01224eac000413b68169"), expected, 16) &&
          !memcmp(expected, tag, 16), "chacha20-poly1305 vector");
}

static void frames(void) {
    uint8_t wire[256], part[256], data[127], out[127];
    const char *get = "GET / HTTP/1.1\r\nHost: test\r\n\r\n";
    uint64_t hash = 1;
    check(http_read((const uint8_t *)get, strlen(get), &hash) &&
          hash == fold(fold(fold(1, 16), 12), 2), "HTTP lines");
    check(!http_read(TEXT("GET / HTTP/1.1\r\n\r\n"), &hash), "missing Host");
    const char *chunk = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n3\r\nabc\r\n0\r\n\r\n";
    size_t n = http_write(wire, sizeof wire, 1, 1, TEXT("abc"));
    check(n == strlen(chunk) && !memcmp(wire, chunk, n), "chunked response");
    check(!http_write(wire, n - 1, 1, 1, TEXT("abc")), "short HTTP buffer");

    for (unsigned i = 0; i < sizeof data; ++i) data[i] = 'a' + i%26;
    n = ws_write(wire, sizeof wire, 0, 0, 0x01020304, data, sizeof data);
    check(n == sizeof data + 8 && wire[1] == 254 && wire[8] == ('a' ^ 1), "masked frame");
    for (size_t split = 0; split <= n; ++split) {
        check(ws_write(part, split, 0, 0, 0x01020304, data, sizeof data) == split &&
              ws_write(part + split, n - split, split, 0, 0x01020304, data, sizeof data) == n - split &&
              !memcmp(part, wire, n), "WebSocket write resumption");
    }
    wire[0] = 0x81;
    check(ws_text(wire, n, 1, out, sizeof out) == sizeof data && !memcmp(out, data, sizeof data),
          "WebSocket text decode");
    check(!ws_text(wire, n - 1, 1, out, sizeof out) && !ws_text(wire, n, 0, out, sizeof out),
          "WebSocket length and mask");
    wire[8] = 0xff;
    check(!ws_text(wire, n, 1, out, sizeof out), "WebSocket malformed UTF-8");

    struct h2 r = {0};
    n = h2_write(wire, sizeof wire, 0, 0, NULL, 0);
    check(n == 33 && h2_read(&r, wire, n, out, sizeof out) == 1, "HTTP/2 preface");
    n = h2_write(wire, sizeof wire, 3, 0, data, sizeof data);
    check(n == sizeof data + 9, "HTTP/2 data");
    for (size_t i = 1; i < n; ++i) {
        memset(out, 0, sizeof out);
        check(h2_read(&r, wire, i, out, sizeof out) == 0 &&
              h2_read(&r, wire + i, n - i, out, sizeof out) == 1 &&
              !memcmp(data, out, sizeof data), "HTTP/2 data reassembly");
        check(!h2_credit(&r, 126, 127) && h2_credit(&r, 127, 127), "HTTP/2 window");
    }
    wire[5] |= 128;
    check(h2_read(&r, wire, n, out, sizeof out) < 0, "HTTP/2 invalid stream");
}

static void routing(void) {
    struct route routes[3] = {0};
    struct address ip;
    check(parse_network("0.0.0.0/0", &routes[0].network) &&
          parse_network("10.0.9.19/16", &routes[1].network) &&
          parse_network("10.0.9.255/24", &routes[2].network), "IPv4 networks");
    for (unsigned i = 0; i < 3; ++i) routes[i].value = i + 1;
    check(parse_network("10.0.9.1/32", &ip) && lookup(routes, 3, ip).value == 3,
          "longest matching prefix");
    check(parse_network("::ffff:192.0.2.1/120", &ip) && ip.hi == 0 &&
          ip.lo == UINT64_C(0xffffc0000200) && !lookup(routes, 3, ip).value, "IPv6 network");
    check(parse_network("ffff::/0", &ip) && !ip.hi && !ip.lo, "IPv6 default");
    check(!parse_network("::/129", &ip) && !parse_network("192.0.2.1/33", &ip), "CIDR widths");
    struct dns_answer a;
    const uint8_t record[] = {1,'x',0,0,1,0,1,0,1,2,3,0,4,203,0,113,1};
    check(dns_read(record, sizeof record, &a) && a.size == 3 && a.owner[1] == 'x' &&
          a.ttl == 0x10203 && a.address[2] == 113, "A record");
    for (size_t i = 0; i < sizeof record; ++i) check(!dns_read(record, i, &a), "short A record");
}

static void documents(void) {
    check(cbor_valid(TEXT("\xa1\x61x\x82\x01\x18\x20")), "nested CBOR");
    check(!cbor_valid(TEXT("\x81")) && !cbor_valid(TEXT("\x18\x17")) &&
          !cbor_valid(TEXT("\x61\xff")) && !cbor_valid(TEXT("\x00\x01")), "malformed CBOR");
    uint8_t out[128];
    const char *html = "<a href=\"a&amp;b&quot;&#39;\">&lt;&gt;&amp;\"</a>";
    size_t n = html_link("a&b\"'", TEXT("<>&\""), out, sizeof out);
    check(n == strlen(html) && !memcmp(html, out, n), "HTML text vs attributes");
    check(!html_link("a&b\"'", TEXT("<>&\""), out, n - 1), "short HTML buffer");
    struct uri u;
    check(uri_path("https://x:80/a/.././b%7E?q", &u) && u.port == 80 && u.used == 5 &&
          !memcmp(u.encoded, "%2Fb~", 5) && u.length == 3 && !memcmp(u.decoded, "/b~", 3), "URI path");
    check(!uri_path("https://x:80/%2f", &u) && !uri_path("https://x:80/%", &u), "bad path escape");
}

static void collections(void) {
    struct tree t;
    tree_init(&t);
    struct entry row, all[128];
    for (unsigned i = 0; i < 128; ++i) check(tree_insert(&t, (struct entry){i, i+10}), "tree fill");
    check(!tree_insert(&t, (struct entry){128, 1}) && tree_insert(&t, (struct entry){16, 7}) &&
          tree_find(&t, 16, &row) && row.value == 7, "upsert at capacity");
    for (unsigned i = 0; i < 128; ++i) {
        unsigned key = (i*31) & 127;
        check(tree_remove(&t, key) && !tree_remove(&t, key), "tree erase");
        size_t n = tree_range(&t, 0, 127, all, 128);
        check(n == 127 - i, "tree range size");
        for (size_t j = 0; j < n; ++j) {
            check(all[j].key != key && (!j || all[j].key > all[j-1].key), "tree order");
            check(all[j].value == (all[j].key == 16 ? 7 : all[j].key + 10), "tree values");
        }
    }
    check(!tree_lower_bound(&t, 0, &row), "empty tree");
    uint8_t buf[3], out[3];
    struct byte_ring q = {buf, 3, 0, 0};
    check(ring_push(&q, 42) && ring_pop(&q) == 42 && ring_pop(&q) == -1, "pop empty");
    check(ring_write(&q, TEXT("abc")) && !ring_push(&q, 1) && ring_peek(&q, 2) == 'c' &&
          ring_read(&q, out, 3) && !memcmp(out, "abc", 3), "wrapped ring");
    struct timers timers;
    timers_init(&timers);
    uint64_t a = schedule(&timers, 5, 1), tag;
    check(a && schedule(&timers, 5, 2) && cancel_timer(&timers, a) &&
          schedule(&timers, 5, 3) && !cancel_timer(&timers, a), "stale timer handle");
    check(!pop_due(&timers, 4, &tag) && pop_due(&timers, 5, &tag) && tag == 2 &&
          pop_due(&timers, 5, &tag) && tag == 3 && !pop_due(&timers, 5, &tag), "stable timers");
    uint64_t mask = UINT64_MAX;
    check(slab_alloc(&mask) == 64 && slab_free(&mask, 63) && !slab_free(&mask, 63) &&
          slab_alloc(&mask) == 63, "last slab page");
}

static void input_streams(void) {
    uint8_t out[8];
    struct reader r = {4, 0, 0};
    const uint8_t *wire = (const uint8_t *)"a\nb\n";
    check(commit_input(&r, 1) && !read_line(&r, wire, out, 8), "partial line");
    check(!commit_input(&r, 4) && commit_input(&r, 3), "reader limit");
    check(!read_line(&r, wire, out, 1) && read_line(&r, wire, out, 2) == 2 &&
          out[0] == 'a' && out[1] == '\n', "line delimiter");
    check(read_line(&r, wire, out, 2) == 2 && out[0] == 'b' && !r.end, "reader reset");
    uint64_t hash = 0;
    check(sexpr_events(TEXT("(x \"a\")"), &hash) == 4 &&
          hash == fold(fold(fold(fold(0, 257), 770), 1030), 519), "S-expression offsets");
    check(!sexpr_events(TEXT("(x"), &hash) && !sexpr_events(TEXT("() )"), &hash) &&
          !sexpr_events(TEXT("(\"x)"), &hash), "unbalanced S-expression");

    const char *src = "# url\n[service]\nendpoint = \"a=b#c\"\nflag = true\nx = -2\n";
    const char *canonical = "[service]\nendpoint=\"a=b#c\"\nflag=true\nx=-2";
    size_t pos;
    char text[64];
    check(config_roundtrip(src, text, sizeof text, &pos) == strlen(canonical) &&
          pos == 0 && !strcmp(text, canonical), "config canonical form");
    check(!config_roundtrip(src, text, strlen(canonical) - 1, &pos), "config short output");
    check(!config_roundtrip("[service]\nendpoint=1\nendpoint=2", text, sizeof text, &pos),
          "config duplicate");
}

static void split_frames(void) {
    uint8_t data[64], wire[67];
    for (unsigned i = 0; i < 64; ++i) data[i] = i;
    struct echo_frame f = {0};
    check(!frame_input(&f, data, 64), "empty echo frame");
    data[0] = 63;
    check(frame_input(&f, data, 1) == 1 && !f.ready &&
          frame_input(&f, data + 1, 63) == 63 && f.ready, "split frame");
    check(frame_ack(&f, 5) && !frame_ack(&f, 60) && frame_ack(&f, 59) && !f.ready,
          "partial ack");
    struct mux client = {.odd = 1}, server = {0};
    check(!mux_send(&client, syn, 2, 0, NULL, wire), "mux stream parity");
    check(mux_send(&client, syn, 1, 0, NULL, wire) == 3 &&
          mux_step(&server, wire, 3) == 1, "open stream");
    check(!mux_send(&server, grant, 1, 1, NULL, wire), "excess credit");
    for (size_t i = 0; i <= 67; ++i) {
        check(mux_send(&client, data_frame, 1, 64, data, wire) == 67 &&
              !mux_send(&client, data_frame, 1, 1, data, wire), "credit exhausted");
        check(mux_step(&server, wire, i) == (i == 67), "partial mux");
        if (i < 67) check(mux_step(&server, wire+i, 67-i) == 1, "mux end");
        check(!memcmp(server.inbox+3, data, sizeof data), "mux split payload");
        check(mux_send(&server, grant, 1, 64, NULL, wire) == 3 &&
              mux_step(&client, wire, 3) == 1, "credit restored");
    }
}

static void suite_cases(void) {
    struct word_ring q = {0};
    uint64_t value;
    for (unsigned i = 0; i < 64; ++i) check(word_push(&q, i), "word queue");
    check(!word_push(&q, 0), "full queue");
    for (unsigned i = 0; i < 64; ++i)
        check(word_pop(&q, &value) && value == i, "word order");
    check(!word_pop(&q, &value), "empty queue");
    struct word_map m = {0};
    check(word_put(&m, 0, 1) && word_put(&m, 4096, 2) && word_delete(&m, 0), "collision");
    check(word_put(&m, 4096, 3) && word_get(&m, 4096, &value) && value == 3,
          "map update beyond tombstone");
    check(word_delete(&m, 4096) && !word_get(&m, 4096, &value), "map delete");
    const uint32_t numbers[] = {5, 8, 7, 1};
    check(filter_sum(numbers, 4, 7, 9) == 27, "strict filter");
}

static void states(void) {
    uint8_t buf[65];
    struct byte_ring q = {buf, sizeof buf, 63, 0};
    struct trace_event event = {7, 8, 9, 1, {55}}, output;
    check(record_event(&q, &event), "wrapped trace");
    buf[0] ^= 1;
    check(!pop_event(&q, 7, &output) && q.size == 64, "trace integrity");
    buf[0] ^= 1;
    check(!pop_event(&q, 8, &output) && pop_event(&q, 7, &output) &&
          output.time == 8 && output.actor == 9 && output.kind == 1 && output.data[0] == 55,
          "trace sequence");
    struct node a = {.id = 1}, b = {.id = 2};
    check(timeout_node(&a) && !propose(&a, 9), "candidate cannot append");
    receive(&a, receive(&b, request(&a, 2)));
    check(propose(&a, 9) && a.commit == 0, "proposal before majority");
    struct message m = request(&a, 2);
    m.prev = 42;
    check(!receive(&b, m).ok && !b.used, "reject wrong log prefix");
    m.prev = 0;
    receive(&a, receive(&b, m));
    check(a.commit == 1 && b.log[0].value == 9 && b.commit == 0, "quorum commit");
    receive(&b, request(&a, 2));
    check(b.used == 1 && b.commit == 1, "heartbeat commits follower");
}

static void access_cases(void) {
    uint64_t words[] = {UINT64_MAX, UINT64_MAX ^ (UINT64_C(1) << 63)};
    check(cardinality(words, 2) == 127 && first_free(words, 2) == 127,
          "bitmap final vacancy");
    check(!cardinality(words, 0) && !first_free(words, 0), "empty bitmap");
    uint64_t keys[] = {1, 1, 2, UINT64_MAX};
    check(!first_equal(keys, 4, 1) && first_equal(keys, 4, UINT64_MAX) == 3 &&
          first_equal(keys, 4, 3) == 4, "first duplicate or end");
    uint32_t runs[] = {2, 2, 2, 9, 9, 11};
    check(!dedup(runs, 0) && dedup(runs, 6) == 3 && runs[0] == 2 &&
          runs[1] == 9 && runs[2] == 11, "deduplicate runs");
    check(find_slice(TEXT("aab"), "ab") == 1 && find_slice(TEXT("ab"), "abc") == 2 &&
          !find_slice(TEXT(""), ""), "substring limits");
    size_t start;
    check(!trim_span(TEXT(" \t\r\n"), &start) && start == 4 &&
          trim_span(TEXT("\va\fb "), &start) == 3 && start == 1, "trim only edges");
}

static void quota_cases(void) {
    struct bucket b[2] = {0};
    uint8_t reply[4];
    check(!quota(b, 0, "=0north", 7, reply) && !quota(b, 0, "+other", 6, reply),
          "quota invalid request");
    check(quota(b, 0, "?south", 6, reply) && !memcmp(reply + 1, "M00", 3), "quota missing");
    check(quota(b, 0, "=4north", 7, reply) && !memcmp(reply + 1, "S40", 3), "quota set");
    for (unsigned i = 0; i < 4; ++i)
        check(quota(b, 0, "+north", 6, reply) && reply[1] == 'A', "quota grant");
    check(quota(b, 4999999999, "+north", 6, reply) && !memcmp(reply + 1, "W44", 3),
          "quota window before expiration");
    check(quota(b, 5000000000, "+north", 6, reply) && !memcmp(reply + 1, "A31", 3),
          "quota simultaneous expiration");
}

static void boundary_cases(void) {
    uint8_t packet[] = {[12] = 1, 'x', 0, 192, 12};
    uint8_t labels[255], wire[64] = {0};
    size_t size;
    check(dns_expand(packet, sizeof packet, 15, labels, &size) == 2 &&
          size == 3 && !memcmp(labels, packet + 12, 3), "DNS pointer");
    check(!dns_question(labels, size, 28, wire, 6) && !wire[0] &&
          dns_question(labels, size, 28, wire, 7) == 7 &&
          !memcmp(wire, "\1x\0\0\34\0\1", 7), "DNS short and exact question");
    packet[16] = 15;
    check(!dns_expand(packet, sizeof packet, 15, labels, &size) &&
          !dns_expand(packet, 16, 15, labels, &size), "DNS self reference and split pointer");
    check(decode_uri("%00%aF+", wire, 3) == 3 && !wire[0] && wire[1] == 175 && wire[2] == '+' &&
          decode_uri("X%G0", wire, 3) == SIZE_MAX && decode_uri("X%", wire, 3) == SIZE_MAX &&
          decode_uri("X%01", wire, 1) == SIZE_MAX && !wire[0], "URI transactional decode");
    check(!csv_quote(TEXT("\""), 1, wire, 5) && !wire[0] &&
          csv_quote(TEXT("\""), 1, wire, 6) == 6 && !memcmp(wire, "\"\"\"\"\r\n", 6),
          "CSV doubled quote");
    static const char reply[] = "*3\r\n+ok\r\n:-7\r\n$6\r\nqueued\r\n";
    check(!resp_array(-7, wire, 8) && resp_array(-7, wire, sizeof wire) == sizeof reply - 1 &&
          !memcmp(wire, reply, sizeof reply - 1), "RESP signed integer");
    check(!cbor_integer(0, 256, wire, 2) && !cbor_integer(2, 256, wire, 3) &&
          cbor_integer(1, 256, wire, 3) == 3 && wire[0] == 0x39 && wire[1] == 1 && !wire[2],
          "CBOR negative argument width");
}

static void exchange_cases(void) {
    uint64_t hash = 1;
    static const uint8_t batch[] = "POST / HTTP/1.1\r\nHost: a\r\nContent-Length: 1\r\n\r\nx"
                                   "GET / HTTP/1.1\r\nHost: b\r\n\r\n";
    for (size_t n = 0; n + 1 < sizeof batch; ++n)
        check(!request_batch(batch, n, 2, &hash), "incomplete pipeline");
    check(request_batch(batch, sizeof batch - 1, 2, &hash) &&
          !request_batch(batch, sizeof batch - 1, 1, &hash), "exact request count");
    check(!request_batch(TEXT("POST / HTTP/1.1\r\nHost: a\r\nTransfer-Encoding: chunked\r\n\r\ng\r\n"),
                         1, &hash), "invalid chunk length");
    struct writer tx = {0};
    uint8_t out[32], delta[] = {0, 0, 0, 2};
    check(!h2_control(&tx, out, 8, 0, 0, delta, 4, 0, 0), "missing SETTINGS");
    check(h2_control(&tx, out, 4, 0, 0, NULL, 0, 0, 0) == 9, "start control stream");
    check(!h2_control(&tx, out, 8, 0, 0, delta, 4, INT32_MAX-1, 0) && tx.status == 3,
          "connection credit overflow");
    check(h2_control(&tx, out, 8, 0, 1, delta, 4, INT32_MAX-1, 0) == 13 &&
          out[3] == 8 && out[8] == 1 && !memcmp(out+9, delta, 4), "stream credit only");
    struct fragment fragment = {0};
    check(!ws_frame(&fragment, out, 0, 1, 0, TEXT("x")), "orphan continuation");
    check(ws_frame(&fragment, out, 1, 0, 0, TEXT("\xc2")) == 3 &&
          !ws_frame(&fragment, out, 0, 1, 0, TEXT("x")), "split invalid UTF-8");
}

static void profile_cases(void) {
    uint8_t wide[] = {0x3b, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
    check(cbor_valid(wide, sizeof wide), "negative 64-bit argument");
    for (size_t n = 0; n < sizeof wide; ++n)
        check(!cbor_valid(wide, n), "incomplete 64-bit argument");
    wide[0] = 0xbb;
    check(!cbor_valid(wide, sizeof wide), "map length overflow");
    check(cbor_valid(TEXT("\xa2\x01\xf4\x02\xf6")) &&
          !cbor_valid(TEXT("\xa2\x01\xf4\x01\xf6")), "duplicate CBOR key");
    uint32_t x[] = {UINT32_MAX, 2, 0, 1}, y[] = {2, 1, 0, 0};
    check(zip_sum(x, y, 0, 17) == 17 && zip_sum(x, y, 4, 0) == (UINT64_C(1) << 32),
          "32-bit products, 64-bit sum");
    check(partition_below(x, 4, 2) == 2 && !x[0] && x[1] == 1 && x[2] == UINT32_MAX && x[3] == 2,
          "stable selected prefix");
}

static void checksum_splits(void) {
    static const uint8_t data[] = "123456789";
    size_t n = sizeof data - 1;
    for (size_t pos = 0; pos <= n; ++pos) {
        uint32_t first = crc32c_update(UINT32_MAX, data, pos);
        check(~crc32c_update(first, data + pos, n - pos) == 0xe3069283, "CRC32C split");
        uint32_t a = adler_update(1, data, pos);
        check(adler_update(a, data + pos, n - pos) == 0x091e01de, "Adler-32 split");
    }
}

static void numbers_cases(void) {
    uint8_t out[20] = {42};
    struct number x = read_number(TEXT("-9223372036854775808"), signed_decimal);
    check(x.ok && x.bits == (uint64_t)INT64_MIN, "minimum signed decimal");
    check(!write_number(out, 19, x.bits, signed_decimal) && out[0] == 42, "short integer buffer");
    check(write_number(out, 20, x.bits, signed_decimal) == 20 &&
          !memcmp(out, "-9223372036854775808", 20), "format signed minimum");
    x = read_number(TEXT("18446744073709551615"), decimal);
    check(x.ok && x.bits == UINT64_MAX, "maximum unsigned decimal");
    check(!read_number(TEXT("18446744073709551616"), decimal).ok, "decimal overflow");
    check(!read_number(TEXT("00000000000000000"), hexadecimal).ok, "hex width");
    check(!read_number(TEXT("-"), signed_decimal).ok, "missing digits");
    check(write_number(out, 20, 0xabc, hexadecimal) == 3 && !memcmp(out, "abc", 3), "format hex");
}

static void draws_cases(void) {
    uint64_t state = 0, actions[2], reference = 0;
    check(draw(&state, 0, UINT64_MAX) == UINT64_C(0xe220a8397b1dcdaf), "full-width draw");
    state = 0;
    check(draw_signed(&state, INT64_MIN, INT64_MAX) == INT64_C(0x6220a8397b1dcdaf),
          "full signed draw");
    check(draw_signed(&state, INT64_MIN, INT64_MIN) == INT64_MIN, "singleton draw");
    state = 0;
    draw_actions(&state, actions, 2, 1, 0);
    for (unsigned i = 0; i < 4; ++i) random64(&reference);
    check(!actions[0] && !actions[1] && state == reference, "two draws per action");
    uint8_t out[2] = {0, 42};
    check(draw_slice(&state, out, 1, 1) == 1 && out[1] == 42, "generated slice boundary");
}

static void sequences_cases(void) {
    uint32_t data[] = {6, 4, 4, 2}, out[4] = {0};
    check(seq_rank(data, 4, 4) == 1 && seq_rank(data, 4, 3) == 3, "descending lower bound");
    check(seq_find(data, 4, 4, 0) == 1 && seq_find(data, 4, 4, 1) == 2, "first and last");
    check(!seq_any(data, 0, 6) && seq_all(data, 0, 0), "empty quantifiers");
    check(seq_extreme(data, 4, 4, 0) == 1, "first tied minimum");
    check(seq_filter(data, 4, out, 5) == 3 && !memcmp(out, data+1, 3*sizeof *out),
          "stable filter");
    check(seq_indexed(data, 4, 1) == 19 && seq_select(data, 4, 1, 5) == 11, "sequence folds");
}

static void octets_cases(void) {
    uint32_t x;
    check(read_scalar(TEXT("!\xf4\x8f\xbf\xbf"), 1, &x) == 4 && x == 0x10ffff, "largest scalar");
    check(!read_scalar(TEXT("\xf4\x90\x80\x80"), 0, &x) && !x, "scalar above limit");
    check(!read_scalar(TEXT("\xed\xa0\x80"), 0, &x) && !x, "surrogate");
    check(!read_scalar(TEXT("\xe0\x9f\xbf"), 0, &x) && !x, "overlong encoding");
    check(!read_scalar(TEXT("\xc2"), 0, &x) && !x, "short scalar");
    check(compare_bytes(TEXT("abc"), TEXT("a")) == 2, "prefix length difference");
    check(affix(TEXT("abc"), TEXT("bc"), 1) && !affix(TEXT("abc"), TEXT("bc"), 0), "suffix");
    uint8_t dst[3] = {1, 2, 3};
    check(!copy_bytes(dst, 2, TEXT("abc")) && dst[0] == 1, "short copy leaves output alone");
}

static void buffers_cases(void) {
    uint8_t dst[8] = {0};
    struct input in = {0};
    check(refill(&in, TEXT("ab:c"), 4), "commit four");
    struct chunk part = take_until(&in, dst, 3, ':');
    check(part.stop == 0 && part.count == 3 && !memcmp(dst, "ab:", 3), "delimiter at limit");
    check(!refill(&in, TEXT("x"), 1) && take_byte(&in) == 'c', "preserve unread bytes");
    check(take_byte(&in) == 256 && take_until(&in, dst, 0, 0).stop == 1, "empty read");
    size_t used = 0;
    struct progress a = append_digits(dst, 3, &used, 12345, 0);
    check(!a.complete && a.next == 3 && !memcmp(dst, "123", 3), "partial decimal");
    check(!drain(dst, &used, 4) && used == 3 && drain(dst, &used, 2), "partial drain");
    struct progress b = append_digits(dst, 3, &used, 12345, a.next);
    check(b.complete && b.next == 5 && !memcmp(dst, "345", 3), "decimal resume");
}

static void fields_cases(void) {
    const uint8_t wire[] = {34, 'a', 34, 34, 'b', 34, 13, 10};
    uint8_t dst[8] = {71}, text[] = {'a', 34, 'b'};
    check(put_field(dst, 7, text, 3, 1) == 0 && dst[0] == 71, "CSV short destination");
    check(put_field(dst, 8, text, 3, 1) == 8 && !memcmp(dst, wire, 8), "CSV quote and CRLF");
    struct csv_in r = {0};
    struct field f = next_field(&r, wire, 3, dst, 1, 0);
    check(f.kind == 0 && f.written == 1 && f.consumed == 3, "split quote");
    f = next_field(&r, wire+3, 5, dst+1, 0, 1);
    check(f.kind == 1 && !f.consumed && !f.written, "blocked quote");
    f = next_field(&r, wire+3, 5, dst+1, 2, 1);
    check(f.kind == 3 && f.written == 2 && !memcmp(dst, text, 3), "resume quote");
    check(next_field(&r, wire, 1, dst, 8, 1).kind == 5 &&
          next_field(&r, wire, 8, dst, 8, 1).kind == 5, "sticky CSV error");
}

static void paths_cases(void) {
    struct item p = next_query(TEXT("a&b=&=v"), 0);
    check(p.key.present && !p.value.present && p.next == 2, "absent query value");
    p = next_query(TEXT("a&b=&=v"), 2);
    check(p.value.present && !p.value.size && p.next == 5, "empty query value");
    uint8_t dst[16] = {73};
    check(uri_unescape(TEXT("abc%"), dst, 16) == SIZE_MAX && dst[0] == 73, "short escape");
    check(uri_escape(TEXT("+/?"), dst, 16) == 9 && !memcmp(dst, "%2B%2F%3F", 9), "URI bytes");
    check(clean_path(TEXT("/a/%7E/../b"), dst, 16, 1) == 4 && !memcmp(dst, "/a/b", 4),
          "remove decoded segment");
}

static void indices_cases(void) {
    uint64_t words[2] = {0, 0};
    check(replace_bit(words, 2, 63, 1) && replace_bit(words, 2, 64, 1), "word boundary");
    check(!replace_bit(words, 1, 64, 0) && read_bit(words, 2, 64), "short bitmap");
    check(!replace_bit(words, 2, 63, 1) && words[0] == UINT64_C(1)<<63, "idempotent set");
    uint32_t a[] = {UINT32_MAX, 7, 7, 0};
    qsort(a, 4, sizeof *a, order32);
    check(first_equal32(a, 4, 7) == 1 && first_equal32(a, 4, 8) == 4, "first duplicate");
    check(first_equal32(a, 0, 0) == 0 && first_equal32(a, 4, UINT32_MAX) == 3, "search limits");
}

static void dispatch_cases(void) {
    struct echo_session c = {0};
    struct plan p = dispatch(&c, input_bytes, TEXT("\002a"));
    check(p.action == reading && p.used == 2 && p.from == 2 && p.to == 3, "partial input");
    p = dispatch(&c, input_bytes, TEXT("b\001c"));
    check(p.action == writing && p.used == 1 && !memcmp(c.bytes, "\002ab", 3), "frame boundary");
    check(!dispatch(&c, input_bytes, TEXT("\001c")).used, "writer blocks input");
    p = dispatch(&c, sent_bytes, NULL, 1);
    check(p.action == writing && p.from == 1 && p.to == 3, "partial acknowledgement");
    check(dispatch(&c, end_input, NULL, 0).action == writing, "drain pending bytes");
    check(dispatch(&c, sent_bytes, NULL, 2).action == finished, "drain ends on last byte");
    check(dispatch(&c, reset_peer, NULL, 0).action == finished, "terminal state");
    c = (struct echo_session){0};
    check(dispatch(&c, input_bytes, TEXT("\100")).action == malformed, "long frame");
    c = (struct echo_session){0};
    check(dispatch(&c, sent_bytes, NULL, 0).action == malformed, "unsolicited acknowledgement");
}

static void subnet_cases(void) {
    struct address v4 = {0, 0xc00002ff, 4, 24}, host = {0, 0xc0000201, 4, 32};
    struct address v6 = {0x20010db800000000, UINT64_MAX, 6, 65};
    struct address peer = {v6.hi, UINT64_C(1)<<63, 6, 128};
    uint8_t out[44] = {0};
    check(covers(v4, host) && !covers(host, v4) && !covers(v4, v6), "IPv4 subnet");
    check(covers(v6, peer), "IPv6 bit 65");
    peer.lo--;
    check(!covers(v6, peer), "other half of /64");
    check(!print_network(v4, out, 11) && !out[0], "short prefix write");
    check(print_network(v4, out, 12) == 12 && !memcmp(out, "192.0.2.0/24", 12), "clear host bits");
    struct policy p = {.capacity = 2};
    check(install(&p, v4, 11) && install(&p, host, 0), "install zero-valued route");
    struct route r = resolve(&p, host);
    check(!r.value && r.network.bits == 32, "zero beats nonzero fallback");
    host.bits = 24;
    check(install(&p, host, 13) && p.count == 2 && !install(&p, v6, 22), "upsert when full");
    r = resolve(&p, host);
    check(r.value == 13 && r.network.lo == 0xc0000200, "canonical lookup");
}

static void queue_cases(void) {
    struct fifo q = {.capacity = 3};
    uint8_t out[4] = {0};
    check(enqueue(&q, TEXT("abcd")) == 3 && inspect(&q, 3) == 256, "short enqueue");
    check(discard(&q, NULL, 1) == 1 && enqueue(&q, TEXT("ef")) == 1, "reuse front");
    check(discard(&q, out, UINT64_MAX) == 3 && !memcmp(out, "bce", 4), "saturating skip");
    check(sat_add(UINT64_MAX-1, 1) == UINT64_MAX && sat_add(UINT64_MAX, 1) == UINT64_MAX,
          "saturating clock");
    struct agenda a = {0};
    uint64_t t = book(&a, 5, 2);
    check(t && book(&a, 5, 3) && book(&a, 4, 4), "schedule ties");
    check(!poll_due(&a, 3).ticket && agenda_first(&a).deadline == 4, "before deadline");
    check(agenda_cancel(&a, t) && !agenda_cancel(&a, t), "stale ticket");
    check(book(&a, 5, 1) && poll_due(&a, 4).tag == 4 && poll_due(&a, 5).tag == 3 &&
          poll_due(&a, 5).tag == 1 && !agenda_first(&a).ticket, "stable expiry after reuse");
}

static void record_cases(void) {
    uint8_t src[] = { [12] = 1,'x',0, 192,12, 0,5, 0,1, 1,2,3,4, 0,2, 192,12 };
    uint8_t out[40] = {0};
    size_t n;
    check(expand_record(src, sizeof src, 15, out, 15, &n) == 14 && !n && !out[0],
          "alias needs expanded output");
    check(expand_record(src, sizeof src, 15, out, 16, &n) == 14 && n == 16 &&
          !memcmp(out, "\001x\000\000\005\000\001\001\002\003\004\000\003\001x\000", 16),
          "canonical alias with corrected length");
    check(!expand_record(src, sizeof src-1, 15, out, sizeof out, &n) && !n, "short RDATA");
    src[28] = 27;
    check(!expand_record(src, sizeof src, 15, out, sizeof out, &n), "self reference");
    src[18] = 16;
    src[27] = src[28] = 0;
    check(expand_record(src, sizeof src, 15, out, sizeof out, &n) == 14 && n == 15,
          "empty text segments");
    src[28] = 1;
    check(!expand_record(src, sizeof src, 15, out, sizeof out, &n), "truncated text segment");
}

static void lzblock_cases(void) {
    uint8_t raw[129], wire[133];
    for (unsigned i = 0; i < sizeof raw; ++i) raw[i] = i;
    check(pack(raw, sizeof raw, wire, sizeof wire) == 133 && wire[2] == 127 &&
          !memcmp(wire+3, raw, 128) && wire[131] == 0 && wire[132] == 128,
          "split literal run");
    memset(wire, 0xcc, sizeof wire);
    check(!pack(raw, sizeof raw, wire, 132) && wire[131] == 0xcc && wire[132] == 0xcc,
          "no partial literal tag");
    const uint8_t repeat[] = {10,0,1,'A','Z',132,2,0,0};
    check(unpack(repeat, 8, raw, 10) == 10 && !memcmp(raw, "AZAZAZAZAZ", 10),
          "two-byte overlapping match");
    check(unpack(repeat, 9, raw, 10) == SIZE_MAX, "trailing block tag");
}

static void reply_cases(void) {
    struct reply_atom tree[] = {{'%',1,NULL,0}, {'+',0,TEXT("k")}, {'~',2,NULL,0},
                                {'#',1,NULL,0}, {'$',0,TEXT("A\0B")}};
    const char expected[] = "%1\r\n+k\r\n~2\r\n#t\r\n$3\r\nA\0B\r\n";
    size_t n = sizeof expected-1;
    uint8_t out[64] = {0};
    check(format_reply(tree, 5, out, n-1) == n && out[0] == 0, "short RESP output");
    check(format_reply(tree, 4, out, n) == 0 && out[0] == 0, "incomplete RESP set");
    check(format_reply(tree, 5, out, n) == n && !memcmp(out, expected, n), "RESP map");
    tree[3].value = 2;
    check(!format_reply(tree, 5, out, n), "invalid RESP truth value");
    struct reply_atom low = {':',INT64_MIN,NULL,0};
    check(format_reply(&low, 1, out, 64) == 23 &&
          !memcmp(out, ":-9223372036854775808\r\n", 23), "minimum RESP integer");
}

static void h2out_cases(void) {
    struct h2_sender s = {.client=1, .last=INT32_MAX};
    uint8_t out[64] = {0};
    check(send_frame(&s, out, 32, 4, 0, 0, NULL, 0, 0, 0).status == 17 &&
          !s.started && !out[0], "preface must fit");
    check(send_frame(&s, out, 33, 4, 0, 0, NULL, 0, 0, 0).bytes == 33 &&
          !memcmp(out, "PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n", 24) && out[27] == 4,
          "HTTP/2 preface and settings");
    check(send_frame(&s, out, 64, 0, 1, 1, TEXT("abc"), 4, 2).status == 3,
          "insufficient stream credit");
    check(send_frame(&s, out, 64, 1, 0, 1, TEXT("x"), 0, 0).bytes == 10 && s.pending == 1,
          "begin field section");
    check(send_frame(&s, out, 64, 6, 0, 0, TEXT("12345678"), 0, 0).status == 1 && s.pending == 1,
          "no interleaved ping");
    check(send_frame(&s, out, 64, 9, 255, 1, TEXT("y"), 0, 0).bytes == 10 && !s.pending &&
          out[4] == 4 && out[9] == 'y', "end field section and ignore unknown flags");
}

static void socketout_cases(void) {
    struct socket_sender s = {0};
    uint8_t out[8];
    check(queue_socket(&s, 2, 1, TEXT("AB"), 0x01020304), "queue socket frame");
    check(flush_socket(&s, out, 3) == 3 && s.pending == 5 &&
          !queue_socket(&s, 9, 1, NULL, 0, 0), "blocked midway through mask key");
    check(flush_socket(&s, out+3, 5) == 5 && !s.pending &&
          !memcmp(out, "\x82\x82\x01\x02\x03\x04@@", 8), "masked frame");
    check(!queue_socket(&s, 1, 1, TEXT("\xf4\x90\x80\x80"), 0), "invalid text scalar");
    s.server = 1;
    check(!queue_socket(&s, 8, 1, TEXT("\x03\xf2"), 0), "server close code 1010");
    s.server = 0;
    check(queue_socket(&s, 8, 1, TEXT("\x03\xf2"), 0) && flush_socket(&s, out, 8) == 8 &&
          !queue_socket(&s, 2, 1, NULL, 0, 0), "client close precludes more data");
}

static void journal_cases(void) {
    struct journal q = {.capacity=64};
    struct log_event e = {.kind=77};
    uint8_t payload[32] = {1,2,3};
    check(journal_push(&q, 7, 9, 11, NULL, 0) && journal_push(&q, 8, 9, 12, NULL, 0),
          "two empty trace records");
    check(!journal_push(&q, 9, 9, 13, payload, 32) && q.first == 0 && q.next == 2,
          "non-overwriting queue stays full");
    q.overwrite = 1;
    check(journal_push(&q, 9, 9, 13, payload, 32) && q.first == 2 && q.used == 64,
          "discard two events for one");
    q.data[0] ^= 1;
    check(!journal_decode(q.data, q.used, &e) && e.kind == 77, "bad trace checksum");
    q.data[0] ^= 1;
    check(journal_pop(&q, &e) && e.seq == 2 && e.tick == 13 && e.actor == 9 && e.kind == 9 &&
          e.size == 32 && !memcmp(e.payload, payload, 32), "trace payload survives eviction");
    q.first = q.next = UINT64_MAX;
    check(!journal_push(&q, 0, 0, 0, NULL, 0), "trace has no next sequence number");
}

static void branches_cases(void) {
    struct ordered a = {0};
    uint64_t keys[128], values[128];
    check(!ordered_edge(&a, 1) && !ordered_bound(&a, 0), "empty ordered index");
    for (unsigned i = 0; i < 128; ++i)
        check(ordered_put(&a, 254-2*i, i), "fill ordered index");
    check(!ordered_put(&a, 1, 77) && ordered_put(&a, 2, 0), "only updates at capacity");
    check(ordered_drop(&a, 0) && !ordered_drop(&a, 0) && ordered_put(&a, UINT64_MAX, 81),
          "recycle ordered slot");
    const struct ordered_item *e = ordered_bound(&a, 253);
    check(e && e->key == 254 && e->value == 0, "lower bound inside gap");
    check(ordered_scan(&a, 254, UINT64_MAX, keys, values) == 2 &&
          keys[1] == UINT64_MAX && values[1] == 81, "inclusive ordered scan");
}

static void alarms_cases(void) {
    struct virtual_time c = {0};
    struct agenda a = {0};
    check(jump_to(&c, UINT64_MAX-2) == UINT64_MAX-2 && jump_to(&c, 1) == UINT64_MAX-2,
          "clock cannot rewind");
    uint64_t t = alarm_after(&a, &c, 9, 42);
    check(t && alarm_after(&a, &c, 2, 0) && !poll_due(&a, c.tick).ticket,
          "saturated timers not due early");
    check(elapse(&c, 3) == UINT64_MAX && poll_due(&a, c.tick).ticket == t &&
          !agenda_cancel(&a, t), "saturation preserves order and invalidates handle");
    struct reminder event = poll_due(&a, c.tick);
    check(event.ticket && !event.tag && !a.count, "zero tag is present");
}

static void names_cases(void) {
    uint8_t msg[19] = {7, 9, 1, 0, 0, 1, [12]=1, 'H', 0, 0, 1, 0, 1};
    uint8_t reply[19];
    memcpy(reply, msg, sizeof msg);
    reply[2] = 0x81;
    reply[13] = 'h';
    check(response_match(msg, 19, reply, 19) == 19 && !response_match(msg, 19, reply, 18),
          "DNS question case and length");
    reply[12] = 192;
    reply[13] = 12;
    check(!response_match(msg, 19, reply, 19), "DNS question pointer loop");
    uint8_t out[4] = {88};
    check(!name_write(msg+12, 3, out, 2) && out[0] == 88 && !name_write(msg+12, 4, out, 4),
          "atomic DNS name write");
    check(name_write(msg+12, 3, out, 3) == 3 && !memcmp(out, msg+12, 3), "DNS name copy");
}

static void addresses_cases(void) {
    struct address_parts p;
    const char *s = "x://a@[::1]:65535?#";
    check(split_address(s, strlen(s), &p) && p.user.size == 1 && p.host.size == 5 &&
          p.number == 65535 && !p.path.size && p.query.present && !p.query.size &&
          p.fragment.present && !p.fragment.size, "IPv6 and empty URI components");
    check(split_address("a/b:c", 5, &p) && !p.scheme.present && p.path.size == 5 &&
          !p.query.present, "relative URI with colon");
    check(!split_address("//x:65536", 9, &p) && !split_address("//a@b@c", 7, &p) &&
          !split_address("//[v1.]", 7, &p) && !split_address("/%0g", 4, &p),
          "invalid URI components");
}

static void prefixes_cases(void) {
    struct prefix_index t = {0};
    struct address a, ip;
    check(parse_network("192.0.2.81/25", &a) && a.lo == 0xc0000200 &&
          !parse_network("192.0.2.81/025", &ip), "strict dotted CIDR");
    check(prefix_put(&t, a, 9) && parse_network("0.0.0.0/0", &a) && prefix_put(&t, a, 1) &&
          parse_network("192.0.2.127/32", &ip) && prefix_best(&t, ip).value == 9,
          "longest match beats later default");
    ++ip.lo;
    check(prefix_best(&t, ip).value == 1 && parse_network("::ffff:192.0.2.128/128", &ip) &&
          !prefix_best(&t, ip).network.family, "trie separates mapped addresses");
    check(parse_network("::/0", &a) && prefix_put(&t, a, 3) && prefix_put(&t, a, 0) &&
          t.count == 3 && prefix_best(&t, ip).network.family == 6 && !prefix_best(&t, ip).value,
          "zero-valued IPv6 default remains present");
}

static void markup_cases(void) {
    struct mark_writer w = {0};
    uint8_t out[32] = {0};
    struct mark_attr attrs[] = {{"title", TEXT("\"'")}, {"title", TEXT("x")}};
    check(mark_open(&w, out, sizeof out, "span", attrs, 2).code == mark_duplicate && !w.depth,
          "duplicate attributes leave writer empty");
    struct mark_result r = mark_open(&w, out, 7, "span", attrs, 1);
    check(r.code == mark_space && r.required == 26 && !w.used && !out[0], "atomic short tag");
    check(mark_open(&w, out, sizeof out, "span", attrs, 1).code == mark_ok &&
          !memcmp(out, "<span title=\"&quot;&#39;\">", 26), "attribute quoting");
    check(mark_finish(&w).code == mark_unclosed &&
          mark_close(&w, out, sizeof out, "div").code == mark_mismatch, "unclosed tag");
    w.used = 0;
    check(mark_text(&w, out, 32, TEXT("<\"&")).used == 10 && !memcmp(out, "&lt;\"&amp;", 10) &&
          mark_close(&w, out, 32, "span").used == 17 && mark_finish(&w).code == mark_ok,
          "reset keeps open tag and text quotes");
}

static void pages_cases(void) {
    struct word_ring q = {0};
    for (unsigned i = 0; i < 64; ++i) check(word_push(&q, i), "fill page queue");
    for (unsigned i = 0; i < 41; ++i) {
        uint64_t ticket;
        check(word_pop(&q, &ticket) && ticket == i, "oldest page");
        check(word_push(&q, UINT64_MAX-i), "replace page");
    }
    check(!word_push(&q, 0), "page queue overflow");
    check(word_at(&q, 0) == 41 && word_at(&q, 22) == 63 &&
          word_at(&q, 23) == UINT64_MAX && word_at(&q, 63) == UINT64_MAX-40,
          "logical page index across wrap");
}

static void atoms_cases(void) {
    const char *text = "(;x\nword)";
    struct node_span span;
    size_t p = 0, depth = 0;
    check(read_node(text, 9, 1, &p, &depth, &span) == node_open &&
          span.depth == 0 && depth == 1, "open list");
    check(read_node(text, 9, 1, &p, &depth, &span) == node_word &&
          span.depth == 1 && span.begin == 4 && span.end == 8, "word after comment");
    check(read_node(text, 9, 1, &p, &depth, &span) == node_close &&
          span.depth == 0 && !depth, "close list");
    p = 0;
    check(read_node("(", 1, 0, &p, &depth, &span) == node_limit && !p, "depth cap");
    check(read_node(")", 1, 1, &p, &depth, &span) == node_extra && !p, "extra close");
    const char escaped[] = {34, 92, 'v'};
    check(read_node(escaped, 3, 1, &p, &depth, &span) == node_escape && p == 2,
          "invalid escape position");
}

static void settings_cases(void) {
    struct options t;
    const char *text = "[net]\nport=42\n[log]\nport=-0";
    check(!read_options(&t, text, strlen(text), 2, 0) && t.count == 2 &&
          option_index(&t, "log", "port") == 1 && t.rows[1].kind == 1 &&
          !t.rows[1].bits && t.rows[0].bits == 42, "scoped typed options");
    check(read_options(&t, "x=1\nx=2", 7, 2, 0) == 2 && !t.count,
          "duplicate option clears table");
    check(read_options(&t, text, strlen(text), 1, 0) == 3 && !t.count,
          "option slot shortage");
    const char *pair = "a=\"abc\"\nb=\"d\"";
    check(read_options(&t, pair, strlen(pair), 2, 3) == 4 && !t.used && !t.count,
          "option string shortage");
    check(!read_options(&t, pair, strlen(pair), 2, 4) && t.used == 4,
          "exact option pool");
}

static void derivations_cases(void) {
    static const uint8_t expected[33] = {
        0xe5, 0x60, 0xc9, 0x13, 0x5a, 0x19, 0x0c, 0x0c, 0xd8, 0x8d, 0x16,
        0xd5, 0x64, 0x2a, 0x37, 0x17, 0xc2, 0x84, 0x29, 0xa1, 0xf9, 0x52,
        0x0a, 0xa3, 0x78, 0x6a, 0x2b, 0x6d, 0x1e, 0xe6, 0xe3, 0xb5, 0x21
    };
    uint8_t salt[32], key[32], info[12], out[34];
    for (unsigned i = 0; i < 32; ++i) {
        salt[i] = 255-i;
        key[i] = i ? 17+i : 0;
    }
    for (unsigned i = 0; i < 12; ++i) info[i] = 13*i;
    out[33] = 165;
    extract_expand(salt, key, 32, info, 12, out, 33);
    check(out[33] == 165 && !memcmp(out, expected, 33), "partial second HKDF block");
}

static void emission_cases(void) {
    uint8_t out[12];
    memset(out, 165, sizeof out);
    check(!array_item(out, 12, 0, 1, "-01") && !array_item(out, 12, 0, 1, "1e-"),
          "invalid JSON numbers");
    check(!array_item(out, 8, 1, 0, "\n"), "one byte short JSON escape");
    for (size_t i = 0; i < sizeof out; ++i) check(out[i] == 165, "atomic array item");
    check(array_item(out, 9, 1, 0, "\n") == 9 &&
          !memcmp(out, ",\"\\u000a\"", 9) && out[9] == 165, "JSON escape retry");
}

static void ports_cases(void) {
    struct sender s = {.parity=1};
    uint8_t buf[67] = {0}, data[64] = {1};
    check(send_packet(&s, 1, 2, 0, NULL, 0, buf, 3) == invalid_port, "sender parity");
    check(send_packet(&s, 1, 1, 0, NULL, 0, buf, 3) == sent_ok, "open local port");
    check(send_packet(&s, 2, 1, 64, data, 64, buf, 66) == short_packet &&
          s.ports[0].remaining == 64 && buf[0] == 1, "short send keeps credit");
    check(send_packet(&s, 2, 1, 64, data, 64, buf, 67) == sent_ok &&
          send_packet(&s, 2, 1, 1, data, 1, buf, 4) == exhausted, "local credit");
    check(send_packet(&s, 5, 1, 0, NULL, 0, buf, 3) == sent_ok &&
          send_packet(&s, 2, 1, 1, data, 1, buf, 4) == invalid_port, "reset port");
}

static uint64_t transcript(const uint64_t *words, size_t n) {
    uint64_t h = 1;
    for (size_t i = 0; i < n; ++i) h = fold(h, words[i]);
    return h;
}

static void partitions_cases(void) {
    const uint64_t keys[] = {4, 1, 4, 0, 2};
    const uint64_t expected[] = {4, 0, 2, 4, 4, 3, 2, 0, 2, 4};
    check(selected_keys(1, keys, 5, 1, 3) == transcript(expected, 10),
          "even keys and distinct rank");
}

static void pumps_cases(void) {
    struct pump_queue q = {0};
    transfer_tick(1, &q, 4, 2, TEXT("abcde"), 1);
    check(q.ready == 1 && q.pending == 2 && !memcmp(q.data, "bcd", 3), "partial transfer");
    transfer_tick(1, &q, 4, 2, TEXT("xy"), 3);
    check(!q.ready && q.pending == 3 && !memcmp(q.data, "dxy", 3), "writer retains suffix");
}

static void replies_cases(void) {
    const char expected[] = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n0\r\n\r\n";
    size_t n = sizeof expected-1;
    uint8_t data[sizeof expected];
    memset(data, 165, sizeof data);
    check(!put_reply(data, n-1, 200, "OK", 2, TEXT(""), 1) && data[0] == 165,
          "short HTTP response");
    check(put_reply(data, n, 200, "OK", 2, TEXT(""), 1) == n &&
          !memcmp(data, expected, n) && data[n] == 165, "empty chunked response");
    check(!put_reply(data, n, 204, "", 0, TEXT(""), 0) &&
          !put_reply(data, n, 200, "a\nb", 3, TEXT(""), 0), "forbidden HTTP response");
}

static void prefaces_cases(void) {
    const uint8_t settings[] = {0, 0, 6, 4, 0, 0, 0, 0, 0, 0, 4, 128, 0, 0, 0};
    const uint64_t expected[] = {
        9, 17, 17, 165, 165, 165, 165, 165, 165, 165, 165, 165, 165, 165, 165,
        6, 3, 3, 0, 4, 128, 0, 0, 0, 165, 165, 165, 165, 165, 165,
        0, 0, 6, 6
    };
    check(settings_trace(1, settings, sizeof settings, 0, 9, 0) == transcript(expected, 34),
          "initial window overflow after SETTINGS retry");
}

static void csvrows_cases(void) {
    const uint64_t progress[] = {1, 2, 0, 3, 2, 1};
    uint64_t h = fold(transcript(progress, 6), '"');
    for (unsigned i = 1; i < 64; ++i) h = fold(h, 165);
    h = fold(fold(fold(h, 4), 0), 0);
    for (unsigned i = 0; i < 64; ++i) h = fold(h, 165);
    check(csv_prefix(1, "\"\"\"\"", 4, 0) == h, "retry doubled CSV quote");
}

static void respin_cases(void) {
    const uint64_t expected[] = {'*', 4, 1, 4, 1, 0, ':', 8, 0, 0, 0, 0, 1, 8};
    check(resp_prefix(1, "*1\r\n:0\r\n", 8) == transcript(expected, 14),
          "last RESP item closes the frame");
    check(resp_prefix(1, ":9223372036854775808\r\n", 22) == fold(fold(1, 2), 20),
          "RESP overflow stops at last digit");
}

static void vacancies_cases(void) {
    uint64_t occupied = UINT64_MAX ^ (UINT64_C(1) << 63);
    uint64_t h = fold(fold(fold(fold(1, 63), 1), 63), 0);
    check(vacancies_sample(1, 63, 2, 64) == fold(fold(h, occupied), 63),
          "duplicate release at page 63");
}

static void rangefills_cases(void) {
    check(rangefills_sample(1, 0, 128, 1) == fold(fold(fold(1, 1), 1024), 1),
          "first replacement on a fully drained tree");
    check(rangefills_sample(1, 0, 7, 0) == fold(1, 0), "empty range buffer");
}

static void renewals_cases(void) {
    uint64_t h = 1;
    for (unsigned tag = 1; tag <= 64; ++tag) h = fold(fold(h, 0), tag);
    check(renewals_sample(1, 0, 1, 1) == h, "replaced timer goes last on a tie");
}

static void pointers_cases(void) {
    uint64_t root = fold(fold(fold(fold(1, 4), 1), 'A'), 0);
    check(pointers_sample(1, 0, 1, 1) == root, "one label and pointer to root");
    uint64_t three = pointers_sample(1, 0, 63, 3);
    check(pointers_sample(1, 0, 63, 4) == fold(three, 0), "DNS size limit");
    uint64_t sixteen = pointers_sample(1, 0, 1, 16);
    check(pointers_sample(1, 0, 1, 17) == fold(sixteen, 0), "DNS pointer limit");
}

static void backrefs_cases(void) {
    uint64_t h = fold(1, 37);
    for (unsigned j = 0; j < 37; ++j) h = fold(h, 99);
    check(backrefs_sample(1, 99, 1, 4) == h, "two overlapping runs of one byte");
    h = fold(1, 39);
    for (unsigned j = 0; j < 39; ++j) h = fold(h, 37*(j < 7 ? j%3 : 0));
    check(backrefs_sample(1, 0, 3, 4) == h, "second run repeats the last byte");
}

static void continuations_cases(void) {
    const uint8_t plain[] = {2, 1, 0, 137, 1, '!', 128, 1, 37};
    uint64_t h = 1;
    for (unsigned j = 0; j < sizeof plain; ++j) h = fold(h, plain[j]);
    check(continuations_sample(1, 0, 1, 1, 1) == h, "ping between server fragments");
    const uint8_t masked[] = {2, 129, 17, 51, 85, 119, 17,
                              128, 129, 255, 221, 187, 153, 218};
    h = 1;
    for (unsigned j = 0; j < sizeof masked; ++j) h = fold(h, masked[j]);
    check(continuations_sample(1, 0, 1, 0, 0) == h, "client resets mask on continuation");
}

static void adlercuts_cases(void) {
    check(adlercuts_sample(1, 0, 0, 2047) == UINT64_C(0xa414f6f4442ea249),
          "Adler checkpoint before half block");
    check(adlercuts_sample(1, 0, UINT32_MAX, 4095) == UINT64_C(0xb019d93465f54fc9),
          "Adler final byte after high starting sums");
}

static void keyblocks_cases(void) {
    check(keyblocks_sample(1, 0, 1, 0, 31) == UINT64_C(0x6fd8089f514b8b6c),
          "PBKDF2 zero byte with empty salt");
    check(keyblocks_sample(1, 0, 129, 64, 97) == UINT64_C(0x17079f39d35ee1a5),
          "PBKDF2 partial fourth output block");
}

static void logtails_cases(void) {
    check(logtails_sample(1, 0, 1, 0) == UINT64_C(0xacbf12ebc4fd5d66),
          "log with one-byte tag");
    check(logtails_sample(1, 0, 12, 31) == UINT64_C(0x741d06b90991d794),
          "full line at final log offset");
}

static void srvwindows_cases(void) {
    check(srvwindows_sample(1, 0, 1, 1) == UINT64_C(0x84f8e896b33e1ecd),
          "SRV single-byte labels");
    check(srvwindows_sample(1, 0, 63, 63) == UINT64_C(0x8e19edf5f48e71ad),
          "SRV maximum labels");
}

static void pageorder_cases(void) {
    check(pageorder_sample(1, 0, 1, 1) == UINT64_C(0x5b6c609bccca2b17),
          "renew one page at a shared deadline");
    check(pageorder_sample(1, 0, 63, 67) == UINT64_C(0x91e32af87db036),
          "leave one original lease");
}

static void nestcuts_cases(void) {
    check(nestcuts_sample(1, 0, 1, 0) == UINT64_C(0xcf48c3673dd3613),
          "one JSON array with a split literal");
    check(nestcuts_sample(1, 0, 64, 3) == UINT64_C(0xd605b37d091dcf15),
          "JSON child beyond depth limit");
}

static void dnsheads_cases(void) {
    check(dnsheads_sample(1, 0, 11, 12) == UINT64_C(0x20db1dd7106b147),
          "rewrite from preserved fields after a short header");
    check(dnsheads_sample(1, 255, 65535, 65536) == UINT64_C(0xb3c9448da933ec64),
          "rotate counts without writing an oversized packet");
}

static void dotquads_cases(void) {
    check(dotquads_sample(1, 0, 0, 0) == UINT64_C(0x346b7ceeae2d7b37),
          "leading zero and the default route");
    check(dotquads_sample(1, 1, 3, 32) == UINT64_C(0x5ec81900d014fd53),
          "oversized last octet and exact host route");
}

static void slidemoves_cases(void) {
    check(slidemoves_sample(1, 0, 4096, 1) == UINT64_C(0xc8baed3607cce817),
          "move a whole snapshot by one byte");
    check(slidemoves_sample(1, 9, 4097, 127) == UINT64_C(0x78755bd601cfbe2b),
          "reject an oversized snapshot before a shorter reverse move");
}

static void fileviews_cases(void) {
    check(fileviews_sample(1, 0, 4095, 31) == UINT64_C(0x1be45b3d9aab120b),
          "clip the file after the longest valid path");
    check(fileviews_sample(1, 31, 4096, 65) == UINT64_C(0x7e0e0379be7170a),
          "retry an oversized path without its last byte");
}

static void zipweights_cases(void) {
    check(zipweights_sample(1, 0, 1, 1) == UINT64_C(0x9806689cb5c56d9f),
          "empty prefix with maximum unsigned weight");
    check(zipweights_sample(1, 129, 129, 31) == UINT64_C(0xf3f97294feb0e2e),
          "empty suffix after the longest staggered product");
}

static void objectkeys_cases(void) {
    check(objectkeys_sample(1, 0, 1, 0) == UINT64_C(0x1dbed8666bef0284),
          "single zero key needs a Unicode escape");
    check(objectkeys_sample(1, 61, 31, 92) == UINT64_C(0xabe87eea555b67a3),
          "quote a final backslash before the key delimiter");
}

static void argviews_cases(void) {
    check(argviews_sample(1, 0, 2, 2) == UINT64_C(0xe75d4a49726629c1),
          "empty argument and missing index");
    check(argviews_sample(1, 63, 129, 5) == UINT64_C(0x2cb08d8d0e66df22),
          "shifted arguments and reuse");
}

static void clocksteps_cases(void) {
    check(clocksteps_sample(1, 0, 3, 0) == UINT64_C(0xfcb8b084c99e0bf),
          "stationary clocks");
    check(clocksteps_sample(1, 127, 4096, 255) == UINT64_C(0x9c4651b083159a86),
          "clock saturation");
}

static void fusedmaps_cases(void) {
    check(fusedmaps_sample(1, 0, 7, 1) == UINT64_C(0x0),
          "sparse filter");
    check(fusedmaps_sample(1, 255, 129, 256) == UINT64_C(0x9dff89f3873534eb),
          "all elements selected");
}

static void hexfields_cases(void) {
    check(hexfields_sample(1, 0, 1, 0) == UINT64_C(0x654d2692a8098db9),
          "no prior field");
    check(hexfields_sample(1, 95, 17, 103) == UINT64_C(0x7dc1e17f478e014e),
          "invalid field after valid prefixes");
}

static void utfstrides_cases(void) {
    check(utfstrides_sample(1, 0, 7, 1) == UINT64_C(0x2e87e4bc86604c5c),
          "seven-byte ASCII runs");
    check(utfstrides_sample(1, 47, 31, 4) == UINT64_C(0x1c9da38cc4ae235b),
          "four-byte tail cuts");
}

static void configout_cases(void) {
    check(configout_sample(1, 0, 1, 0) == UINT64_C(0xfa747d0b66defa01),
          "empty configuration string");
    check(configout_sample(1, 63, 64, 15) == UINT64_C(0x7c51185179bd5f19),
          "maximum section name");
}

static void byteorder_cases(void) {
    check(byteorder_sample(1, 0, 7, 0) == UINT64_C(0xc8bca6366577571),
          "matching binary spans");
    check(byteorder_sample(1, 127, 127, 128) == UINT64_C(0xe31a2fb9e5ed7013),
          "leading high bit difference");
}

static void signedcuts_cases(void) {
    check(signedcuts_sample(1, 8, 19, 1) == UINT64_C(0xff2c039bc19379d6),
          "minimum signed decimal");
    check(signedcuts_sample(1, 7, 20, 3) == UINT64_C(0x58052d91cc2cd131),
          "leading plus sign");
}

static void ringrelay_cases(void) {
    check(ringrelay_sample(1, 0, 11, 1) == UINT64_C(0x918d0f80f270c839),
          "single byte relay backpressure");
    check(ringrelay_sample(1, 63, 63, 33) == UINT64_C(0x97fde02684251a3d),
          "wrapped transfer and queue tails");
}

static void sxoffsets_cases(void) {
    check(sxoffsets_sample(1, 0, 3, 1) == UINT64_C(0xe11fba111a6a254b),
          "delimiter exceeds the absolute offset");
    check(sxoffsets_sample(1, 7, 63, 3) == UINT64_C(0xd34a1fc0bd5ed412),
          "quoted atom and end at the last byte");
}

static void intties_cases(void) {
    check(intties_sample(1, 0, 7, 1) == UINT64_C(0x321715a4ad858761),
          "all scores tied at the signed minimum");
    check(intties_sample(1, 73, 127, 31) == UINT64_C(0x3ca3686b7f7688d),
          "extreme ties in long sliding windows");
}

static void drawlimits_cases(void) {
    check(drawlimits_sample(1, 0, 63, 3) == UINT64_C(0x2df0d04b2946215e),
          "full signed draw interval");
    check(drawlimits_sample(1, 127, 1, 1) == UINT64_C(0x14695fc74221592e),
          "narrow interval across zero");
}

static void leasehits_cases(void) {
    check(leasehits_sample(1, 0, 3, 0) == UINT64_C(0x31f16dff9a954d66),
          "all keys fit in three pages");
    check(leasehits_sample(1, 63, 64, 17) == UINT64_C(0xf91592f4cc7c7fa7),
          "reuse after filling every page");
}

static void activetags_cases(void) {
    check(activetags_sample(1, 0, 1, 1) == UINT64_C(0xc255f0046856d401),
          "ready again at the next tick");
    check(activetags_sample(1, 51, 64, 64) == UINT64_C(0xc13ffc425323ff63),
          "holds across all four delay classes");
}

static void timejoins_cases(void) {
    check(timejoins_sample(1, 3, 3, 2) == UINT64_C(0x276f2d8c4c6cbb5d),
          "earlier timestamp on an equal gap");
    check(timejoins_sample(1, 57, 64, 5) == UINT64_C(0x79b42b2d200238ab),
          "last timestamp beyond a sparse range");
}

static void ticketmoves_cases(void) {
    check(ticketmoves_sample(1, 1, 7, 1) == UINT64_C(0xff0b6bcb20b95674),
          "equal priorities preserve ticket order");
    check(ticketmoves_sample(1, 63, 64, 37) == UINT64_C(0x1bbf80581051021d),
          "the last ticket uses the high bit");
}

static void runpairs_cases(void) {
    check(runpairs_sample(1, 0, 128, 1) == UINT64_C(0x5f865a9f4c0fff01),
          "singletons fill a wrapped byte ring");
    check(runpairs_sample(1, 9, 31, 31) == UINT64_C(0x588d1b9fd339c8fd),
          "partial runs at both ends");
}

static void lineitems_cases(void) {
    check(lineitems_sample(1, 5, 1, 9) == UINT64_C(0x2ebbdb1f2d59bdbb),
          "negative invoice for a single credit");
    check(lineitems_sample(1, 63, 32, 99999999) == UINT64_C(0xb40d862b6c85d5c0),
          "positive total beyond 32 bits");
}

static void sweepends_cases(void) {
    check(sweepends_sample(1, 0, 3, 1) == UINT64_C(0xe896161907864c1c),
          "three separated unit intervals");
    check(sweepends_sample(1, 63, 63, 64) == UINT64_C(0x4fda83c01329e471),
          "overlapping intervals through the last tick");
}

static void livekeys_cases(void) {
    check(livekeys_sample(1, 0, 1, 3) == UINT64_C(0x86e15602c6669806),
          "each new key expires the preceding observation");
    check(livekeys_sample(1, 63, 31, 64) == UINT64_C(0xdb2d04dfcf05c207),
          "repeated keys survive a window shift");
}

static void bytestuff_cases(void) {
    check(bytestuff_sample(1, 0, 15, 1) == UINT64_C(0xcee96a88880a8041),
          "adjacent delimiters produce unit codes");
    check(bytestuff_sample(1, 1, 253, 256) == UINT64_C(0xd1f93f978a46803b),
          "longest block without a zero");
}

static void pathstack_cases(void) {
    check(pathstack_sample(1, 0, 3, 1) == UINT64_C(0x398bfc61d3af3de9),
          "each new name cancels with a parent");
    check(pathstack_sample(1, 63, 29, 11) == UINT64_C(0xe1d70f9d73832a0f),
          "retained names and escapes between parents");
}

static void wraplines_cases(void) {
    check(wraplines_sample(1, 7, 14, 20) == UINT64_C(0xc1f5a6024938235b),
          "full line with one padding character");
    check(wraplines_sample(1, 63, 115, 8) == UINT64_C(0xb1e73e4020b51e35),
          "short last line with two padding characters");
}

static void schedslots_cases(void) {
    check(schedslots_sample(1, 0, 1, 1) == UINT64_C(0x8278d9dc318567),
          "every idle tick is a possible start");
    check(schedslots_sample(1, 63, 13, 13) == UINT64_C(0x2ec4301b4a862f3),
          "no shared interval long enough");
}

static void beacons_cases(void) {
    check(beacons_sample(1, 0, 3, 1) == UINT64_C(0x8bcda6e1ca1409e6),
          "corner beacon");
    check(beacons_sample(1, 42, 8, 8) == UINT64_C(0x89a97ca93a7b91eb),
          "eight sources on a full grid");
}

static void medians_cases(void) {
    check(medians_sample(1, 6, 2, 127) == UINT64_C(0xe0f66cddba3bc5e8),
          "lower median of two scores");
    check(medians_sample(1, 9, 33, 1) == UINT64_C(0xfa02329191f12ac9),
          "constant median and zero deviation");
}

static void frontkeys_cases(void) {
    check(frontkeys_sample(1, 0, 2, 0) == UINT64_C(0x3e8f9e2204103ee3),
          "all-zero keys with empty suffixes");
    check(frontkeys_sample(1, 63, 8, 1025) == UINT64_C(0x8640217107f953db),
          "full-width keys across carries");
}

static void deltapack_cases(void) {
    check(deltapack_sample(1, 0, 5, 64) == UINT64_C(0x8be049528a5ce078),
          "zero and negative reading changes");
    check(deltapack_sample(1, 61, 17, 1048576) == UINT64_C(0x1b7f7f29ecb388a),
          "wrapped four-byte deltas");
}

static void reachsets_cases(void) {
    check(reachsets_sample(1, 0, 1, 1) == UINT64_C(0x9ffaac085635bc91),
          "no path to an isolated vertex");
    check(reachsets_sample(1, 1, 1, 4) == UINT64_C(0x8a6160004e51d35),
          "self loop and repeated edges");
}

static void jobpaths_cases(void) {
    check(jobpaths_sample(1, 0, 2, 1) == UINT64_C(0x6cb79c22271c8f48),
          "two simultaneous roots");
    check(jobpaths_sample(1, 4, 19, 3) == UINT64_C(0x231630fc6712dabb),
          "shared prerequisites and tied deadlines");
}

static void rimwalk_cases(void) {
    check(rimwalk_sample(1, 0, 1, 1) == UINT64_C(0x00000100000001b3),
          "last seat");
    check(rimwalk_sample(1, 33, 66, 61) == UINT64_C(0xa961acbcdc854ac4),
          "stride across two bitmap words");
}

static void bagvalues_cases(void) {
    check(bagvalues_sample(1, 0, 1, 1) == UINT64_C(0x000365000002e176),
          "exact fit");
    check(bagvalues_sample(1, 63, 1, 1) == UINT64_C(0x08a97b0004e7feab),
          "no item fits");
}

static void rectcover_cases(void) {
    check(rectcover_sample(1, 1, 1, 1) == UINT64_C(0x8c3113c693f4a2fe),
          "single cell");
    check(rectcover_sample(1, 15, 1, 13) == UINT64_C(0xa9137621c9a5f62a),
          "clipped at right edge");
}

static void skyline_cases(void) {
    check(skyline_sample(1, 0, 1, 1) == UINT64_C(0x000365000002e176),
          "single bar");
    check(skyline_sample(1, 21, 61, 1) == UINT64_C(0xf175256b488d614e),
          "level roof");
}

static void minkeys_cases(void) {
    check(minkeys_sample(1, 0, 9, 2) == UINT64_C(0x18a5210383502249),
          "tied starts");
    check(minkeys_sample(1, 51, 11, 256) == UINT64_C(0xdddcb11b9138a827),
          "unsigned byte order");
}

static void borders_cases(void) {
    check(borders_sample(1, 0, 96, 1) == UINT64_C(0x59e0555f10afab6c),
          "all proper prefixes");
    check(borders_sample(1, 15, 5, 13) == UINT64_C(0x00000100000001b3),
          "no proper border");
}

static void rises_cases(void) {
    check(rises_sample(1, 8, 64, 1) == UINT64_C(0xc7fe54a6c002d4b3),
          "equal values cannot extend a subsequence");
    check(rises_sample(1, 19, 43, 257) == UINT64_C(0x2601c4c20243e449),
          "wide score range");
}

static void catchment_cases(void) {
    check(catchment_sample(1, 31, 64, 1) == UINT64_C(0xcb8becfd4e4b0d91),
          "flat surface");
    check(catchment_sample(1, 5, 63, 7) == UINT64_C(0x95167e2f64ebd27e),
          "multiple basins");
}

static void triads_cases(void) {
    check(triads_sample(1, 42, 31, 0) == UINT64_C(0xf86a8c8241e18e99),
          "no edges");
    check(triads_sample(1, 0, 31, 17) == UINT64_C(0x4921a119ac8858a1),
          "complete graph");
}

static void islands_cases(void) {
    check(islands_sample(1, 0, 8, 16) == UINT64_C(0xa3beb44dde664c8c),
          "single full-width island");
    check(islands_sample(1, 7, 8, 0) == UINT64_C(0x08a97b0004e7feab),
          "no land");
}

static void mirrors_cases(void) {
    check(mirrors_sample(1, 12, 48, 1) == UINT64_C(0x568bc3ccc4dfc4d2),
          "all spans match");
    check(mirrors_sample(1, 51, 33, 256) == UINT64_C(0x40a4a35864345e90),
          "wrapping byte values");
}

static void alltokens_cases(void) {
    check(alltokens_sample(1, 3, 4, 8) == UINT64_C(0xd38f5326074c82ef),
          "too few tokens");
    check(alltokens_sample(1, 41, 64, 7) == UINT64_C(0x94e48ca895c0dc81),
          "repeated tokens");
}

static void heatwait_cases(void) {
    check(heatwait_sample(1, 7, 64, 1) == UINT64_C(0x86957827a64ae7b3),
          "no warmer day");
    check(heatwait_sample(1, 22, 31, 11) == UINT64_C(0xdfe88776d59a911c),
          "intervening ties");
}

static void bracketmap_cases(void) {
    check(bracketmap_sample(1, 0, 64, 16) == UINT64_C(0x2589020d85cd846a),
          "all open");
    check(bracketmap_sample(1, 13, 64, 0) == UINT64_C(0xd1ce02f2754b566b),
          "all close");
    check(bracketmap_sample(1, 47, 32, 8) == UINT64_C(0xda6c54b005dbc122),
          "nested and unmatched brackets");
}

static void squaremap_cases(void) {
    check(squaremap_sample(1, 3, 8, 0) == UINT64_C(0x4efe15c813151841),
          "empty grid");
    check(squaremap_sample(1, 21, 8, 16) == UINT64_C(0x75b956cf3e19f827),
          "all possible squares");
    check(squaremap_sample(1, 41, 1, 16) == UINT64_C(0x00000100000001b3),
          "one corner");
}

static void paircost_cases(void) {
    check(paircost_sample(1, 31, 64, 1) == UINT64_C(0xfae2de5f9147b529),
          "no transport needed");
    check(paircost_sample(1, 63, 47, 117) == UINT64_C(0xfd686a040240feb5),
          "transport across sparse sites");
}

static void sharedruns_cases(void) {
    check(sharedruns_sample(1, 2, 33, 1) == UINT64_C(0x13540b5a76d43928),
          "all suffixes match at offset zero");
    check(sharedruns_sample(1, 18, 27, 16) == UINT64_C(0x62e564e49f05442b),
          "partly copied run");
}

static void hopcount_cases(void) {
    check(hopcount_sample(1, 0, 64, 1) == UINT64_C(0xbd21d4c2e065ffc1),
          "blocked at start");
    check(hopcount_sample(1, 29, 1, 7) == UINT64_C(0x0010fe00000e6fcd),
          "already at target");
    check(hopcount_sample(1, 41, 58, 6) == UINT64_C(0x8b58af6426ac14d1),
          "alternative paths");
}

static void dialgaps_cases(void) {
    check(dialgaps_sample(1, 0, 64, 1) == UINT64_C(0x92801163b83a4dca),
          "one marked tick spans the full dial");
    check(dialgaps_sample(1, 0, 12, 16) == UINT64_C(0x6fc7bfd9f5a3c6dc),
          "six gaps share the maximum");
    check(dialgaps_sample(1, 17, 64, 128) == UINT64_C(0x8fde1d220f2d036e),
          "wrap from the last tick to the first mark");
}

static void sumspans_cases(void) {
    check(sumspans_sample(1, 0, 12, 0) == UINT64_C(0x10ab642ac44c0770),
          "overlapping zero runs");
    check(sumspans_sample(1, 0, 12, 13) == UINT64_C(0x257dd4ad5848ad36),
          "target exceeds the total");
    check(sumspans_sample(1, 41, 64, 7) == UINT64_C(0x7f81eee8b04ba942),
          "multiple starts with the same prefix sum");
}

static void gridways_cases(void) {
    check(gridways_sample(1, 0, 8, 0) == UINT64_C(0x4be774f10d76c946),
          "3432 paths across an open grid");
    check(gridways_sample(1, 3, 8, 8) == UINT64_C(0xbcd36f80a0142d91),
          "no path past the second cell");
    check(gridways_sample(1, 63, 1, 16) == UINT64_C(0x365000002e176),
          "start and finish coincide");
}

static void ringlife_cases(void) {
    check(ringlife_sample(1, 2, 7, 90) == UINT64_C(0x1eb6e0dc4fabbbbf),
          "repeating states on a seven-cell ring");
    check(ringlife_sample(1, 63, 63, 184) == UINT64_C(0xaf500bbfa61209da),
          "conserved population of 32 cells");
    check(ringlife_sample(1, 0, 3, 0) == UINT64_C(0xbf87ee6e86f9b33),
          "all cells die after one step");
}

static void movefront_cases(void) {
    check(movefront_sample(1, 0, 16, 3) == UINT64_C(0x28519ec415056e9),
          "repeated access at the front");
    check(movefront_sample(1, 1, 16, 64) == UINT64_C(0x617c91b3f25f003f),
          "untouched suffix stays ordered");
    check(movefront_sample(1, 31, 127, 1) == UINT64_C(0x4ba87155af2f817b),
          "single symbol always at rank zero");
}

static void zigrows_cases(void) {
    check(zigrows_sample(1, 0, 19, 11) == UINT64_C(0x4a58ccdf449a0b24),
          "partial upward pass");
    check(zigrows_sample(1, 63, 32, 2) == UINT64_C(0xf5a1aed1d4a86e86),
          "alternating rows");
    check(zigrows_sample(1, 7, 3, 11) == UINT64_C(0x5a6a8aae2295cf74),
          "empty rows after a short input");
}

static void teamgap_cases(void) {
    check(teamgap_sample(1, 0, 1, 1) == UINT64_C(0x08a97a0004e7fcf8),
          "single team member");
    check(teamgap_sample(1, 11, 4, 7) == UINT64_C(0xd81d67ec23998ab1),
          "too few candidates");
    check(teamgap_sample(1, 31, 64, 64) == UINT64_C(0xf4fc1dea59fcb209),
          "entire roster");
}

static void linecover_cases(void) {
    check(linecover_sample(1, 0, 1, 1) == UINT64_C(0x00000100000001b3),
          "one stop");
    check(linecover_sample(1, 10, 4, 12) == UINT64_C(0x9754960851509f5c),
          "one interval reaches past the end");
    check(linecover_sample(1, 63, 64, 64) == UINT64_C(0x27ce5a7cca9d2cb0),
          "full line coverage");
}

static void pricebars_cases(void) {
    check(pricebars_sample(1, 45, 64, 1) == UINT64_C(0x391674d200713e6e),
          "one flat span");
    check(pricebars_sample(1, 11, 1, 256) == UINT64_C(0x07fefb0acb9f8f18),
          "first quote");
    check(pricebars_sample(1, 17, 53, 5) == UINT64_C(0x8fe62f65f894a2f5),
          "repeated levels");
}

static void boxblurs_cases(void) {
    check(boxblurs_sample(1, 8, 1, 0) == UINT64_C(0x2d471e02eea452bd),
          "one pixel");
    check(boxblurs_sample(1, 18, 8, 0) == UINT64_C(0x2689bbee30247f1f),
          "identity filter");
    check(boxblurs_sample(1, 51, 8, 7) == UINT64_C(0x95dbabe995ea056e),
          "full image average");
}

static void quadloops_cases(void) {
    check(quadloops_sample(1, 37, 15, 0) == UINT64_C(0xb4335c3acad212fb),
          "no edges");
    check(quadloops_sample(1, 1, 4, 16) == UINT64_C(0xa06796ce0b0ad91e),
          "three cycles on four vertices");
    check(quadloops_sample(1, 0, 15, 16) == UINT64_C(0x57bb6d5efacb395c),
          "all cycles present");
}

static void commonseq_cases(void) {
    check(commonseq_sample(1, 43, 48, 1) == UINT64_C(0x174b91bfb215a171),
          "all prefixes match");
    check(commonseq_sample(1, 5, 1, 8) == UINT64_C(0x000d9800000b8ca4),
          "singleton strings");
    check(commonseq_sample(1, 29, 32, 5) == UINT64_C(0xf2d9ce2217c76291),
          "multiple alignments");
}

static void swappairs_cases(void) {
    check(swappairs_sample(1, 7, 1, 8) == UINT64_C(0x3ca25d002257f6ad),
          "no earlier keys");
    check(swappairs_sample(1, 12, 64, 1) == UINT64_C(0x86957827a64ae7b3),
          "ties are not inversions");
    check(swappairs_sample(1, 23, 31, 256) == UINT64_C(0xd719a115845ae14b),
          "wide unordered keys");
}

static void spinloads_cases(void) {
    check(spinloads_sample(1, 1, 1, 17) == UINT64_C(0x0ad05c9c2cdd9794),
          "repeated laps at one site");
    check(spinloads_sample(1, 63, 17, 17) == UINT64_C(0xfc0132d7e71cd774),
          "all starts tie for a full lap");
    check(spinloads_sample(1, 37, 64, 1) == UINT64_C(0x32c8edd8a989dc42),
          "single site windows");
}

static void editrows_cases(void) {
    check(editrows_sample(1, 9, 32, 1) == UINT64_C(0x1db40dc111ac0f81),
          "identical repeated bytes");
    check(editrows_sample(1, 4, 1, 256) == UINT64_C(0x23576c910e7ee612),
          "one substitution");
    check(editrows_sample(1, 37, 23, 3) == UINT64_C(0x0b639939eb42ed27),
          "competing alignments");
}

static void shoremap_cases(void) {
    check(shoremap_sample(1, 1, 8, 0) == UINT64_C(0x575bd8f7a4e244c4),
          "empty sea");
    check(shoremap_sample(1, 3, 8, 16) == UINT64_C(0xc00a87ef5394507e),
          "solid island");
    check(shoremap_sample(1, 0, 8, 12) == UINT64_C(0x9406405632198f17),
          "inland water");
}

static void palparts_cases(void) {
    check(palparts_sample(1, 0, 40, 1) == UINT64_C(0x0fffd6f9662ab031),
          "single palindrome");
    check(palparts_sample(1, 19, 1, 256) == UINT64_C(0x55aac2015284c2a1),
          "one letter partition");
    check(palparts_sample(1, 1, 17, 2) == UINT64_C(0xd4f448e0d5d02c25),
          "multiple minimum partitions");
}

static void ropejoins_cases(void) {
    check(ropejoins_sample(1, 11, 1, 9) == UINT64_C(0x001b300000171948),
          "nothing to join");
    check(ropejoins_sample(1, 6, 64, 1) == UINT64_C(0xc63fb2776ec7641b),
          "uniform lengths");
    check(ropejoins_sample(1, 51, 29, 128) == UINT64_C(0x98777c4a8a5b8447),
          "mixed length joins");
}

static void nextkeys_cases(void) {
    check(nextkeys_sample(1, 0, 4, 2) == UINT64_C(0xfc0b675b0113b3d5),
          "one distinct permutation");
    check(nextkeys_sample(1, 1, 4, 2) == UINT64_C(0xefc654e63224693d),
          "six permutations before the key repeats");
    check(nextkeys_sample(1, 2, 5, 4) == UINT64_C(0x96dd845022c99bf8),
          "successor changes the first byte and reorders the suffix");
}

static void majorities_cases(void) {
    check(majorities_sample(1, 0, 7, 0) == UINT64_C(0x8869e71cff526c06),
          "plurality below half is not a majority");
    check(majorities_sample(1, 2, 7, 6) == UINT64_C(0x7004e985a7b724e5),
          "majority lost to a tie and regained on the next vote");
    check(majorities_sample(1, 4, 96, 12) == UINT64_C(0x2765146c15bd7dd3),
          "every prefix has a unanimous vote");
}

static void fuelstarts_cases(void) {
    check(fuelstarts_sample(1, 0, 64, 0) == UINT64_C(0xd66f1f0c712ed3a2),
          "all 64 stations allow an empty start");
    check(fuelstarts_sample(1, 1, 5, 2) == UINT64_C(0x22b58f1bfa976be8),
          "starting at the first station needs one unit");
    check(fuelstarts_sample(1, 1, 5, 8) == UINT64_C(0x9fb3b435cd5e4f34),
          "a net deficit rules out every empty start");
}

static void lightmap_cases(void) {
    check(lightmap_sample(1, 0, 3, 0) == UINT64_C(0x71076d727b4c3cb5),
          "three lamps in one column light every cell");
    check(lightmap_sample(1, 1, 3, 7) == UINT64_C(0xcced722eb5a0984e),
          "no lights on a grid with walls");
    check(lightmap_sample(1, 1, 4, 10) == UINT64_C(0x18c0f2161b8d7d8d),
          "walls isolate a single lamp");
}

static void codeways_cases(void) {
    check(codeways_sample(1, 0, 7, 2) == UINT64_C(0x7f132d7f25bb9d49),
          "leading zero invalidates the whole string");
    check(codeways_sample(1, 1, 7, 2) == UINT64_C(0xce675fabde526f99),
          "final zero forces a two-digit code");
    check(codeways_sample(1, 1, 8, 10) == UINT64_C(0x3e42225806762bfa),
          "zero following nine leaves no valid split");
}

static void wirecost_cases(void) {
    check(wirecost_sample(1, 0, 4, 2) == UINT64_C(0xf54383a05ace38b1),
          "all points coincide");
    check(wirecost_sample(1, 1, 4, 2) == UINT64_C(0xd717e4796814947d),
          "two zero-length edges and one link between groups");
    check(wirecost_sample(1, 0, 4, 5) == UINT64_C(0x5275757a1a2504e6),
          "two edges tie for the greatest length");
}

static void coinmiss_cases(void) {
    check(coinmiss_sample(1, 0, 4, 2) == UINT64_C(0x775bc2902e2f7a40),
          "four twos cannot make one");
    check(coinmiss_sample(1, 1, 4, 2) == UINT64_C(0x48a59c10b1593906),
          "two ones and two twos cover every sum through six");
    check(coinmiss_sample(1, 1, 4, 5) == UINT64_C(0xfd42d4299b6f93ec),
          "two is missing between one and three");
}

static void elbows_cases(void) {
    check(elbows_sample(1, 0, 3, 1) == UINT64_C(0x4ed743f86cd83673),
          "two marks on one row make no right angles");
    check(elbows_sample(1, 1, 3, 13) == UINT64_C(0xfcc7aa96d6e14550),
          "four right angles at each of nine marked cells");
    check(elbows_sample(1, 2, 3, 8) == UINT64_C(0x7e9edeb7aa52e7ce),
          "two unmarked cells leave sixteen right angles");
}

static void toleruns_cases(void) {
    check(toleruns_sample(1, 2, 1, 0) == UINT64_C(0x9ffaac085635bc91),
          "an empty best run starts at offset zero");
    check(toleruns_sample(1, 0, 8, 0) == UINT64_C(0xc584205c50ae0813),
          "longest unbroken run starts at offset two");
    check(toleruns_sample(1, 2, 8, 1) == UINT64_C(0x76c8b021505cf4e7),
          "one repair gives a run of six starting at offset one");
    check(toleruns_sample(1, 3, 8, 6) == UINT64_C(0xef89d715f9a20080),
          "every gap fits within the repair budget");
}

static void seamcost_cases(void) {
    check(seamcost_sample(1, 0, 3, 2) == UINT64_C(0x67cfaa7025e25670),
          "each bottom cell costs two to reach");
    check(seamcost_sample(1, 1, 3, 5) == UINT64_C(0xe826ec0e80281e80),
          "the cheapest seam ends in the middle column");
    check(seamcost_sample(1, 0, 1, 1) == UINT64_C(0x9ffaac085635bc91),
          "one cell of zero cost");
}

static void ringpicks_cases(void) {
    check(ringpicks_sample(1, 0, 3, 2) == UINT64_C(0x5e19c8798fe3b76c),
          "three adjacent seats permit only one pick");
    check(ringpicks_sample(1, 0, 6, 5) == UINT64_C(0x0b95c0f6f02da424),
          "three possible gaps tie at seven points");
    check(ringpicks_sample(1, 0, 6, 1) == UINT64_C(0x017180cfd8ae0759),
          "all rewards are zero");
}

static void orbitlens_cases(void) {
    check(orbitlens_sample(1, 0, 4, 2) == UINT64_C(0x2764642e0cba279f),
          "all vertices lie on a single four-cycle");
    check(orbitlens_sample(1, 1, 4, 2) == UINT64_C(0x99a075a5284975c1),
          "two fixed points each have one incoming tail");
    check(orbitlens_sample(1, 3, 6, 11) == UINT64_C(0x70cd14a237d56a01),
          "all paths reach the same fixed point");
}

static void boatloads_cases(void) {
    check(boatloads_sample(1, 0, 1, 1) == UINT64_C(0x00000100000001b3),
          "one passenger");
    check(boatloads_sample(1, 17, 48, 1) == UINT64_C(0xbc733e1d5232cff3),
          "no compatible pair");
    check(boatloads_sample(1, 63, 13, 2) == UINT64_C(0x3e97603fc317fea4),
          "odd passenger count");
}

static void bookslots_cases(void) {
    check(bookslots_sample(1, 7, 1, 13) == UINT64_C(0x73b41d49564d352c),
          "single booking");
    check(bookslots_sample(1, 0, 11, 1) == UINT64_C(0xfc2e8776fa232d9c),
          "touching bookings");
    check(bookslots_sample(1, 14, 11, 13) == UINT64_C(0xeee3eb88314cd86c),
          "competing rewards");
}

static void tileways_cases(void) {
    check(tileways_sample(1, 1, 1, 0) == UINT64_C(0x000365000002e176),
          "one vertical tile");
    check(tileways_sample(1, 31, 16, 0) == UINT64_C(0x8908f60db48d44b0),
          "full strip");
    check(tileways_sample(1, 63, 16, 16) == UINT64_C(0x786c00503959770a),
          "all cells blocked");
    check(tileways_sample(1, 0, 7, 6) == UINT64_C(0x697f8c1b2399ec95),
          "isolated cell");
}

static void wildhits_cases(void) {
    check(wildhits_sample(1, 12, 1, 9) == UINT64_C(0x26bd07031f28e66b),
          "pattern longer than text");
    check(wildhits_sample(1, 0, 64, 1) == UINT64_C(0x0425dff54ad4fa1c),
          "wildcard at every end");
    check(wildhits_sample(1, 2, 64, 3) == UINT64_C(0xe63f43cbe1fb4f42),
          "overlapping pattern hits");
}

static void stockfees_cases(void) {
    check(stockfees_sample(1, 1, 1, 0) == UINT64_C(0x709b3f003fc7eeaf),
          "no day to sell");
    check(stockfees_sample(1, 11, 64, 63) == UINT64_C(0xd7b234b26522ab7b),
          "fee exceeds every gain");
    check(stockfees_sample(1, 48, 39, 0) == UINT64_C(0xd9a407677d0a1448),
          "collect every rise");
}

static void onebreak_cases(void) {
    check(onebreak_sample(1, 10, 64, 0) == UINT64_C(0x2472e7fcffd8e041),
          "all zeros");
    check(onebreak_sample(1, 40, 64, 16) == UINT64_C(0x3dd2acdced349f01),
          "all ones");
    check(onebreak_sample(1, 3, 9, 8) == UINT64_C(0x08465e417971197e),
          "tied transition points");
}

static void turnruns_cases(void) {
    check(turnruns_sample(1, 0, 1, 1) == UINT64_C(0x08a6160004e51d35),
          "one level");
    check(turnruns_sample(1, 63, 13, 1) == UINT64_C(0xb9c126d86cf2f7e5),
          "flat signal");
    check(turnruns_sample(1, 17, 12, 2) == UINT64_C(0xee969e90abeffe32),
          "binary runs with ties");
}

static void triswap_cases(void) {
    check(triswap_sample(1, 1, 3, 4) == UINT64_C(0x1152f40009cff9f0),
          "left rotation of three colors");
    check(triswap_sample(1, 16, 3, 12) == UINT64_C(0xdfec9c19029e4f24),
          "right rotation of three colors");
    check(triswap_sample(1, 63, 10, 16) == UINT64_C(0x30b961f8212a420b),
          "single color");
    check(triswap_sample(1, 0, 10, 0) == UINT64_C(0x74dc8307eaafcc29),
          "two colors");
}

static void burstlast_cases(void) {
    check(burstlast_sample(1, 3, 6, 7) == UINT64_C(0x7c48136d1d1a221d),
          "both ends can burst last");
    check(burstlast_sample(1, 63, 9, 1) == UINT64_C(0x30bacef8212cae42),
          "all positions tie at zero");
    check(burstlast_sample(1, 17, 1, 29) == UINT64_C(0x81cc3800497b0ab8),
          "unit neighbors");
}

static void cutnodes_cases(void) {
    check(cutnodes_sample(1, 1, 5, 5) == UINT64_C(0x7692f1b5c796833b),
          "path with three cut vertices");
    check(cutnodes_sample(1, 11, 5, 5) == UINT64_C(0xad3e31ecebcea5fa),
          "isolated vertex and path");
    check(cutnodes_sample(1, 0, 11, 0) == UINT64_C(0x737e1c5859abc1f6),
          "edgeless graph");
    check(cutnodes_sample(1, 63, 11, 16) == UINT64_C(0x544fe7b943acedc7),
          "complete graph");
}

static void freshspan_cases(void) {
    check(freshspan_sample(1, 0, 64, 1) == UINT64_C(0x3801ab593ffd2b4d),
          "all 64 ends tie");
    check(freshspan_sample(1, 1, 1, 26) == UINT64_C(0x96ff568db4ac686c),
          "singleton span");
    check(freshspan_sample(1, 63, 64, 11) == UINT64_C(0xd74987744a44cc06),
          "sliding past repeated symbols");
}

static void shortjobs_cases(void) {
    check(shortjobs_sample(1, 0, 33, 1) == UINT64_C(0xef2e9b350369c327),
          "simultaneous jobs with tied durations");
    check(shortjobs_sample(1, 63, 4, 127) == UINT64_C(0x857ef9f17dd1b669),
          "idle gaps between jobs");
    check(shortjobs_sample(1, 1, 1, 127) == UINT64_C(0x1881bbdc87132019),
          "single job without waiting");
}

static void townhall_cases(void) {
    check(townhall_sample(1, 0, 1, 16) == UINT64_C(0xbdd900c0285687e6),
          "single resident");
    check(townhall_sample(1, 63, 24, 1) == UINT64_C(0x756a7d129dd2cb18),
          "coincident residents");
    check(townhall_sample(1, 17, 2, 16) == UINT64_C(0xc48b07696f947a6f),
          "even split");
}

static void rectpins_cases(void) {
    check(rectpins_sample(1, 0, 8, 0) == UINT64_C(0xe01e375092a5ac79),
          "empty grid");
    check(rectpins_sample(1, 63, 8, 16) == UINT64_C(0xc793403c2c06d131),
          "all corner sets");
    check(rectpins_sample(1, 5, 1, 16) == UINT64_C(0x0000000000000000),
          "one pin");
}

static void queenview_cases(void) {
    check(queenview_sample(1, 0, 8, 0) == UINT64_C(0x00000100000001b3),
          "no pieces");
    check(queenview_sample(1, 63, 8, 16) == UINT64_C(0x15da690dee151976),
          "adjacent blockers");
    check(queenview_sample(1, 7, 1, 16) == UINT64_C(0x0000000000000000),
          "lone queen");
}

static void rowcover_cases(void) {
    check(rowcover_sample(1, 0, 8, 0) == UINT64_C(0x4efe15c813151841),
          "empty cover");
    check(rowcover_sample(1, 63, 8, 16) == UINT64_C(0xbde2091358c8ae99),
          "complete matching");
    check(rowcover_sample(1, 2, 8, 3) == UINT64_C(0xf91115a659eb7640),
          "sparse rows");
}

static void hillpaths_cases(void) {
    check(hillpaths_sample(1, 0, 8, 1) == UINT64_C(0x7c1e642850a09381),
          "flat field");
    check(hillpaths_sample(1, 63, 1, 32) == UINT64_C(0xe139e3007f92bed4),
          "single peak");
    check(hillpaths_sample(1, 15, 7, 8) == UINT64_C(0x523f6e694ee0799d),
          "branching climbs");
}

static void drybasins_cases(void) {
    check(drybasins_sample(1, 0, 8, 1) == UINT64_C(0xfae2de5f9147b529),
          "level ground");
    check(drybasins_sample(1, 63, 2, 16) == UINT64_C(0xae6ead7ca96e3cad),
          "only perimeter cells");
    check(drybasins_sample(1, 14, 8, 16) == UINT64_C(0xaae01128fd1a4302),
          "deep pools");
}

static void treedists_cases(void) {
    check(treedists_sample(1, 0, 1, 32) == UINT64_C(0x000365000002e176),
          "singleton median");
    check(treedists_sample(1, 63, 32, 1) == UINT64_C(0x64ced9fecd85ed1b),
          "two medians on a weighted path");
    check(treedists_sample(1, 0, 32, 32) == UINT64_C(0xcee81a6c0e62f847),
          "star center minimizes distance");
}

static void treeguests_cases(void) {
    check(treeguests_sample(1, 0, 1, 14) == UINT64_C(0x08a97d0004e80211),
          "zero weight ties the empty invitation");
    check(treeguests_sample(1, 63, 14, 1) == UINT64_C(0xb7a904745db18aa6),
          "three optimal path invitations");
    check(treeguests_sample(1, 1, 6, 2) == UINT64_C(0x770bb567ad407c9d),
          "unique invitation of weight nine");
}

static void leafcode_cases(void) {
    check(leafcode_sample(1, 31, 2, 1) == UINT64_C(0x97513208514dbf99),
          "empty leaf code");
    check(leafcode_sample(1, 0, 31, 31) == UINT64_C(0xc4bc57132deb4620),
          "star code repeats its center");
    check(leafcode_sample(1, 63, 31, 1) == UINT64_C(0x0a6db85769db262f),
          "leaf order on a rotated path");
}

static void subshades_cases(void) {
    check(subshades_sample(1, 0, 1, 32) == UINT64_C(0x08a6160004e51d35),
          "singleton color");
    check(subshades_sample(1, 63, 48, 1) == UINT64_C(0xc8c6110de229f15e),
          "one color repeated in every nonleaf subtree");
    check(subshades_sample(1, 0, 48, 32) == UINT64_C(0x8c5c23c4c53259e3),
          "shared colors across star leaves");
}

static void gatewalk_cases(void) {
    check(gatewalk_sample(1, 0, 1, 32) == UINT64_C(0x0e9be24f4c2cc101),
          "no edges on repeated zero length trips");
    check(gatewalk_sample(1, 1, 6, 2) == UINT64_C(0xf6b3674c471de2ef),
          "one stationary trip and one two-edge path");
    check(gatewalk_sample(1, 0, 32, 32) == UINT64_C(0xfcfa17836410ff4b),
          "loads on star edges");
}

static void treecover_cases(void) {
    check(treecover_sample(1, 0, 1, 14) == UINT64_C(0x0000000000000000),
          "root needs its own camera");
    check(treecover_sample(1, 0, 14, 14) == UINT64_C(0x01717fcfd8ae05a6),
          "one camera covers a star");
    check(treecover_sample(1, 63, 14, 1) == UINT64_C(0xf27b63ce35c9137a),
          "five cameras cover fourteen vertices in a path");
    check(treecover_sample(1, 17, 14, 3) == UINT64_C(0x2e4f1c4c70fcf1f2),
          "six cameras across branches");
}

static void shorttags_cases(void) {
    check(shorttags_sample(1, 0, 32, 1) == UINT64_C(0x951028098200a4ed),
          "only the full word is unique");
    check(shorttags_sample(1, 23, 8, 2) == UINT64_C(0xf63ee44f410af318),
          "last two suffixes have no unique prefix");
    check(shorttags_sample(1, 63, 3, 17) == UINT64_C(0x51d16195f1a2b4af),
          "all letters unique");
}

static void spellways_cases(void) {
    check(spellways_sample(1, 0, 20, 5) == UINT64_C(0xce9b96a9ab6c6519),
          "15504 embeddings in a constant word");
    check(spellways_sample(1, 63, 5, 5) == UINT64_C(0x07bbb8b1ac290a1e),
          "one full-length embedding");
    check(spellways_sample(1, 22, 5, 2) == UINT64_C(0x6e29dfc5e83ae67d),
          "last letter of the goal is absent");
}

static void gramcost_cases(void) {
    check(gramcost_sample(1, 11, 7, 1) == UINT64_C(0x0bf1ae6160f36066),
          "every window lacks the requested letter");
    check(gramcost_sample(1, 22, 12, 4) == UINT64_C(0x13f5780c812c3558),
          "only one exact anagram");
    check(gramcost_sample(1, 63, 12, 12) == UINT64_C(0xfd58c31e93482bd3),
          "full window needs one replacement");
    check(gramcost_sample(1, 0, 48, 1) == UINT64_C(0x82ba5016ab6ac6bd),
          "tied best starts at zero and 32");
}

static void tandems_cases(void) {
    check(tandems_sample(1, 0, 40, 1) == UINT64_C(0x96694f1350a0bd51),
          "400 overlapping tandems");
    check(tandems_sample(1, 22, 7, 2) == UINT64_C(0xad33172175811b4e),
          "first byte breaks one of four repeats");
    check(tandems_sample(1, 63, 7, 7) == UINT64_C(0xee66933adc2b0b00),
          "no adjacent repeated blocks");
}

static void blockerase_cases(void) {
    check(blockerase_sample(1, 0, 36, 2) == UINT64_C(0x62147ee520361301),
          "erase a full run of pairs");
    check(blockerase_sample(1, 20, 4, 2) == UINT64_C(0xa13fc0afabb6ef09),
          "removing the center creates another pair");
    check(blockerase_sample(1, 63, 7, 5) == UINT64_C(0xeab77f9908f499ac),
          "no full block");
    check(blockerase_sample(1, 22, 7, 3) == UINT64_C(0xdcd0e15c6c998544),
          "two triples leave one letter");
}

static void wordranks_cases(void) {
    check(wordranks_sample(1, 0, 18, 1) == UINT64_C(0xe33a17ba1530c641),
          "one distinct permutation at every length");
    check(wordranks_sample(1, 63, 4, 11) == UINT64_C(0xa89cf415c6ed575b),
          "second of twelve permutations");
    check(wordranks_sample(1, 6, 8, 4) == UINT64_C(0xc051bf0f64275a86),
          "rank 1359 among 1680 distinct permutations");
}

static void boxloads_cases(void) {
    check(boxloads_sample(1, 9, 1, 1) == UINT64_C(0x0010fa00000e6901),
          "one box");
    check(boxloads_sample(1, 39, 6, 6) == UINT64_C(0x7f4dcfc370c283df),
          "one truck per box");
    check(boxloads_sample(1, 63, 27, 1) == UINT64_C(0x383cd1cd1b1bc016),
          "single load");
}

static void jumpcost_cases(void) {
    check(jumpcost_sample(1, 3, 1, 1) == UINT64_C(0x569ecf00310ff461),
          "start is the goal");
    check(jumpcost_sample(1, 2, 16, 1) == UINT64_C(0x74b300f0bc118777),
          "mandatory consecutive jumps");
    check(jumpcost_sample(1, 17, 14, 5) == UINT64_C(0xb2351773602646d0),
          "multiple cheapest routes");
}

static void endpicks_cases(void) {
    check(endpicks_sample(1, 17, 1, 32) == UINT64_C(0xd0021d0075d9dac6),
          "only one opening");
    check(endpicks_sample(1, 13, 15, 1) == UINT64_C(0x49ca49d200af002d),
          "tying end choices");
    check(endpicks_sample(1, 53, 14, 17) == UINT64_C(0x97a099ab81758f37),
          "unequal ends");
}

static void candyrows_cases(void) {
    check(candyrows_sample(1, 0, 1, 2) == UINT64_C(0x08a6160004e51d35),
          "isolated child");
    check(candyrows_sample(1, 13, 64, 1) == UINT64_C(0x562ce56bff4effb3),
          "all ratings equal");
    check(candyrows_sample(1, 42, 61, 19) == UINT64_C(0xa349d93953e5c2a7),
          "competing slopes");
}

static void changebags_cases(void) {
    check(changebags_sample(1, 1, 48, 1) == UINT64_C(0x85203e7c25883bd3),
          "unreachable odd amounts");
    check(changebags_sample(1, 0, 48, 1) == UINT64_C(0x94d3082279f9b740),
          "one way to make each amount");
    check(changebags_sample(1, 23, 41, 7) == UINT64_C(0x9af5975c2f045eeb),
          "multiple optimal multisets");
}

static void firstbloom_cases(void) {
    check(firstbloom_sample(1, 2, 2, 5) == UINT64_C(0x005f1a000050c0b2),
          "not enough flowers");
    check(firstbloom_sample(1, 1, 5, 5) == UINT64_C(0xe7fd47f995cd3b49),
          "one full row");
    check(firstbloom_sample(1, 57, 33, 1) == UINT64_C(0x79843ae2753b2a9a),
          "one flower per bouquet");
}

static void peelpoints_cases(void) {
    check(peelpoints_sample(1, 7, 1, 1) == UINT64_C(0x9ff747085632db1b),
          "single minimum");
    check(peelpoints_sample(1, 5, 6, 3) == UINT64_C(0xa16bd5822d7d5d06),
          "duplicates on the first of four layers");
    check(peelpoints_sample(1, 63, 24, 11) == UINT64_C(0x4684db5a52022808),
          "eight layers");
}

static void farwalk_cases(void) {
    check(farwalk_sample(1, 7, 1, 1) == UINT64_C(0x9ffaac085635bc91),
          "no other point");
    check(farwalk_sample(1, 5, 6, 3) == UINT64_C(0xb972cbf9dc6da815),
          "farthest distances total seventeen");
    check(farwalk_sample(1, 63, 32, 11) == UINT64_C(0x48980bcb3dd80f20),
          "diameter eighteen");
}

static void midpairs_cases(void) {
    check(midpairs_sample(1, 7, 4, 1) == UINT64_C(0x8fe72b7a4c61b061),
          "three pairings of coincident points");
    check(midpairs_sample(1, 5, 6, 3) == UINT64_C(0xa75e8010622b8af7),
          "two disjoint pairings");
    check(midpairs_sample(1, 63, 16, 11) == UINT64_C(0x1bb2dc8be732beca),
          "eight shared midpoints counting multiplicities");
}

static void halftri_cases(void) {
    check(halftri_sample(1, 7, 3, 1) == UINT64_C(0x18a5210383502249),
          "degenerate triple");
    check(halftri_sample(1, 5, 6, 3) == UINT64_C(0x35ea852e319dbd43),
          "ten triangles with odd doubled area");
    check(halftri_sample(1, 63, 20, 11) == UINT64_C(0x47407dfcf07e39d7),
          "370 half-integral triangles");
}

static void trimarea_cases(void) {
    check(trimarea_sample(1, 7, 2, 1) == UINT64_C(0x1efac5090aef46bb),
          "two singleton boxes");
    check(trimarea_sample(1, 5, 6, 3) == UINT64_C(0x18d56cb2f1b7266d),
          "two deletions halve the area");
    check(trimarea_sample(1, 63, 28, 11) == UINT64_C(0xe45afac61f7459f1),
          "all deletions leave the full box");
}

static void skipstop_cases(void) {
    check(skipstop_sample(1, 7, 3, 1) == UINT64_C(0x18a5200383502096),
          "coincident stops");
    check(skipstop_sample(1, 5, 6, 3) == UINT64_C(0x0470b30227e8b750),
          "two best detours save four steps");
    check(skipstop_sample(1, 63, 32, 11) == UINT64_C(0xeaee9c7c00584628),
          "three ties at eighteen steps");
}

static void deckalign_cases(void) {
    check(deckalign_sample(1, 0, 1, 1) == UINT64_C(0x975497085150a10f),
          "one card in place");
    check(deckalign_sample(1, 23, 6, 4) == UINT64_C(0x9ad100ae60c279a4),
          "shifts two and four tie with two matches");
    check(deckalign_sample(1, 63, 32, 8) == UINT64_C(0x13f1797d3f4e989f),
          "shift twenty-six has six matches");
}

static void deckruns_cases(void) {
    check(deckruns_sample(1, 0, 1, 1) == UINT64_C(0x08a6160004e51d35),
          "one collecting pass");
    check(deckruns_sample(1, 23, 6, 4) == UINT64_C(0x8262820da198cc01),
          "the first swap saves a pass and the third costs one");
    check(deckruns_sample(1, 63, 32, 8) == UINT64_C(0x5b570d0146817673),
          "no swap improves on twelve passes");
}

static void cardblocks_cases(void) {
    check(cardblocks_sample(1, 0, 1, 1) == UINT64_C(0x000366000002e329),
          "no multi-card block");
    check(cardblocks_sample(1, 23, 6, 4) == UINT64_C(0x10346cd4b7b81874),
          "three pairs, a block of four and the full deck");
    check(cardblocks_sample(1, 63, 32, 8) == UINT64_C(0x5a958f26875f0aff),
          "four consecutive blocks including a length of thirty-one");
}

static void flipdeck_cases(void) {
    check(flipdeck_sample(1, 0, 1, 1) == UINT64_C(0x000366000002e329),
          "one card needs no flip");
    check(flipdeck_sample(1, 23, 6, 4) == UINT64_C(0x8787fc14c1606213),
          "flip four, six and four cards");
    check(flipdeck_sample(1, 63, 32, 8) == UINT64_C(0x8152ba5e9f320edd),
          "forty-nine prefix reversals");
}

static void gapjoins_cases(void) {
    check(gapjoins_sample(1, 0, 1, 1) == UINT64_C(0x08a6160004e51d35),
          "one empty slot");
    check(gapjoins_sample(1, 23, 6, 4) == UINT64_C(0x8e1bbcbe70f4416e),
          "longest gap jumps from three to six");
    check(gapjoins_sample(1, 63, 32, 8) == UINT64_C(0x80eb45f0b353d41b),
          "gap lengths sum to 305");
}

static void sightlines_cases(void) {
    check(sightlines_sample(1, 0, 1, 1) == UINT64_C(0x08a97b0004e7feab),
          "no visible pair");
    check(sightlines_sample(1, 23, 6, 4) == UINT64_C(0x7b647a363cd2ac43),
          "seven visible pairs");
    check(sightlines_sample(1, 63, 32, 8) == UINT64_C(0xd8f2e690bb66d535),
          "forty-six visible pairs");
}

static void rollcost_cases(void) {
    check(rollcost_sample(1, 0, 1, 1) == UINT64_C(0x9ffaac085635bc91),
          "one rotation with no inversions");
    check(rollcost_sample(1, 3, 6, 5) == UINT64_C(0xf52a13f86a89d316),
          "five inversions after two left rotations");
    check(rollcost_sample(1, 63, 32, 8) == UINT64_C(0xd725397a192979f1),
          "rotation costs above one byte");
}

static void rangetree_cases(void) {
    check(rangetree_sample(1, 0, 1, 1) == UINT64_C(0x9ffaac085635bc91),
          "root at depth zero");
    check(rangetree_sample(1, 3, 6, 5) == UINT64_C(0x0598952931faa537),
          "first deepest card at position three");
    check(rangetree_sample(1, 63, 32, 1) == UINT64_C(0x850a1e7cd2e88e6e),
          "left spine with depth thirty-one");
}

static void swapsort_cases(void) {
    check(swapsort_sample(1, 0, 1, 1) == UINT64_C(0x9ffaac085635bc91),
          "no neighboring pair");
    check(swapsort_sample(1, 3, 6, 5) == UINT64_C(0xba2a6a742a8aaaac),
          "first swap splits a cycle");
    check(swapsort_sample(1, 63, 32, 8) == UINT64_C(0x6a1f187818c5f757),
          "first of several equally good swaps");
}

static void sortcuts_cases(void) {
    check(sortcuts_sample(1, 0, 1, 1) == UINT64_C(0x08a6160004e51d35),
          "one sortable block");
    check(sortcuts_sample(1, 9, 8, 4) == UINT64_C(0xb769c9ac7b1858e7),
          "rank zero merges four sortable blocks");
    check(sortcuts_sample(1, 63, 32, 1) == UINT64_C(0x63336049f110d0a3),
          "sorted prefixes allow every cut");
}

static void ranktrios_cases(void) {
    check(ranktrios_sample(1, 0, 2, 8) == UINT64_C(0x746f8e5489ababf2),
          "two cards make no triples");
    check(ranktrios_sample(1, 9, 8, 4) == UINT64_C(0xc9243f169de1935b),
          "all six relative orders occur");
    check(ranktrios_sample(1, 63, 32, 1) == UINT64_C(0xaad154273ca73f28),
          "all 4960 triples increase");
}

static void drawring_cases(void) {
    check(drawring_sample(1, 0, 1, 1) == UINT64_C(0x08a97b0004e7feab),
          "last card needs no rotation");
    check(drawring_sample(1, 3, 6, 5) == UINT64_C(0x4eeb99a717c68c07),
          "three backward draws followed by two forward draws");
    check(drawring_sample(1, 9, 8, 4) == UINT64_C(0x5c919f501ef5df5a),
          "rotate eleven steps across eight removals");
}

static void bubblework_cases(void) {
    check(bubblework_sample(1, 4, 1, 3) == UINT64_C(0x08a97b0004e7feab),
          "singleton pass");
    check(bubblework_sample(1, 0, 6, 5) == UINT64_C(0x76548964f90b28aa),
          "last rank crosses four larger cards");
    check(bubblework_sample(1, 63, 32, 1) == UINT64_C(0xec3c52280fafa953),
          "already sorted deck");
}

static void stackdeal_cases(void) {
    check(stackdeal_sample(1, 9, 1, 1) == UINT64_C(0x08a97a0004e7fcf8),
          "single pop");
    check(stackdeal_sample(1, 4, 6, 5) == UINT64_C(0xe9dfaa628e268434),
          "only the maximum lands in place");
    check(stackdeal_sample(1, 2, 6, 5) == UINT64_C(0x2bb2996fdbb67c34),
          "multiple stack releases");
}

static void cardmex_cases(void) {
    check(cardmex_sample(1, 1, 1, 8) == UINT64_C(0x08a6160004e51d35),
          "zero alone");
    check(cardmex_sample(1, 0, 6, 5) == UINT64_C(0x212f305949d964d8),
          "one at the opposite end from zero");
    check(cardmex_sample(1, 4, 6, 5) == UINT64_C(0x23a2baf6b9c885f0),
          "contiguous low ranks");
}

static void rankleaps_cases(void) {
    check(rankleaps_sample(1, 17, 1, 1) == UINT64_C(0x08a97a0004e7fcf8),
          "zero moves from the goal");
    check(rankleaps_sample(1, 1, 6, 5) == UINT64_C(0x7dcccad2462628b1),
          "all cards can reach zero");
    check(rankleaps_sample(1, 3, 6, 5) == UINT64_C(0x9b1f883ff4ffea51),
          "only zero can reach itself");
}

static void tradegain_cases(void) {
    check(tradegain_sample(1, 63, 32, 1) == UINT64_C(0x9f70474400b30ed3),
          "no improving trade");
    check(tradegain_sample(1, 1, 6, 5) == UINT64_C(0xec8bb92507c83cd0),
          "earliest tied partner");
    check(tradegain_sample(1, 3, 6, 5) == UINT64_C(0x874e360331ba6717),
          "remove seven inversions");
}

static void deckends_cases(void) {
    check(deckends_sample(1, 0, 1, 1) == UINT64_C(0x08a97b0004e7feab),
          "one card stays put");
    check(deckends_sample(1, 4, 6, 5) == UINT64_C(0x30881306782e88f4),
          "three low ranks stay together");
    check(deckends_sample(1, 7, 6, 5) == UINT64_C(0xff20aadde72a062e),
          "preserved interval changes");
}

static void deckfloor_cases(void) {
    check(deckfloor_sample(1, 4, 1, 8) == UINT64_C(0x08a97b0004e7feab),
          "one window");
    check(deckfloor_sample(1, 0, 6, 5) == UINT64_C(0x00cfa9e1712ef3fe),
          "floor drops by one at each width");
    check(deckfloor_sample(1, 2, 6, 5) == UINT64_C(0xa549546757a19e26),
          "the third and fourth widths tie");
}

static void trickplay_cases(void) {
    check(trickplay_sample(1, 4, 1, 8) == UINT64_C(0x000366000002e329),
          "no tricks to play");
    check(trickplay_sample(1, 1, 6, 5) == UINT64_C(0x45ee63cb7a9c2618),
          "win twice then discard");
    check(trickplay_sample(1, 3, 6, 5) == UINT64_C(0xcd50095289979093),
          "win every trick");
}

static void pairarcs_cases(void) {
    check(pairarcs_sample(1, 4, 1, 8) == UINT64_C(0x08a97b0004e7feab),
          "unpaired middle rank");
    check(pairarcs_sample(1, 0, 6, 5) == UINT64_C(0x887c406a0bdac758),
          "one pair crosses");
    check(pairarcs_sample(1, 1, 6, 5) == UINT64_C(0x74522f2fb82e3794),
          "two consecutive arcs each cross one later arc");
}

static void rankriffle_cases(void) {
    check(rankriffle_sample(1, 4, 1, 8) == UINT64_C(0x08a97b0004e7feab),
          "stationary singleton");
    check(rankriffle_sample(1, 0, 6, 5) == UINT64_C(0xf22b79b55274c412),
          "three-round cycle");
    check(rankriffle_sample(1, 0, 7, 6) == UINT64_C(0xea7188ff51df8270),
          "odd right half has one extra card");
}

static void deckbalance_cases(void) {
    check(deckbalance_sample(1, 4, 1, 8) == UINT64_C(0x08a6160004e51d35),
          "single point cannot be split");
    check(deckbalance_sample(1, 2, 6, 5) == UINT64_C(0x02dfb16e7bb8ddc2),
          "three exact balances");
    check(deckbalance_sample(1, 63, 32, 8) == UINT64_C(0x208d8ed396ac72c9),
          "full deck reaches the fifth score word");
}

static void deckorbit_cases(void) {
    check(deckorbit_sample(1, 4, 1, 8) == UINT64_C(0x08a97b0004e7feab),
          "one fixed point");
    check(deckorbit_sample(1, 2, 6, 5) == UINT64_C(0xafc88cde877bd9da),
          "six positions in one cycle");
    check(deckorbit_sample(1, 63, 32, 1) == UINT64_C(0xec3c52280fafa953),
          "all positions fixed");
}

static void knockout_cases(void) {
    check(knockout_sample(1, 0, 1, 1) == UINT64_C(0x08a97b0004e7feab),
          "champion without a match");
    check(knockout_sample(1, 1, 6, 5) == UINT64_C(0x7f3576e3a8469db8),
          "second round bye");
    check(knockout_sample(1, 63, 32, 1) == UINT64_C(0xb466fd359976678d),
          "winner plays five rounds");
}

static void deckpark_cases(void) {
    check(deckpark_sample(1, 5, 1, 8) == UINT64_C(0x08a97b0004e7feab),
          "one free slot");
    check(deckpark_sample(1, 1, 4, 5) == UINT64_C(0xc729ef54c087b9a1),
          "wrap past two occupied slots");
    check(deckpark_sample(1, 0, 5, 5) == UINT64_C(0x47709cd0080416cc),
          "last probe crosses every occupied slot");
}

static void dropwave_cases(void) {
    check(dropwave_sample(1, 63, 32, 1) == UINT64_C(0xec3c52280fafa953),
          "no descents");
    check(dropwave_sample(1, 0, 6, 5) == UINT64_C(0x5a7e5be80b57958c),
          "three simultaneous drops");
    check(dropwave_sample(1, 1, 6, 5) == UINT64_C(0x3e5336f2167828b1),
          "one drop in each of three waves");
}

static void deckmerge_cases(void) {
    check(deckmerge_sample(1, 4, 1, 8) == UINT64_C(0xc5527b8a51d3d2db),
          "no comparisons");
    check(deckmerge_sample(1, 63, 32, 1) == UINT64_C(0x3c31be08b29653b9),
          "left halves exhausted first");
    check(deckmerge_sample(1, 1, 6, 5) == UINT64_C(0x20aaa9d24f38ea6a),
          "partial final merge uses five comparisons");
}

static void rankfold_cases(void) {
    check(rankfold_sample(1, 63, 32, 1) == UINT64_C(0xc04a4ffc1caa0d60),
          "best to keep the original order");
    check(rankfold_sample(1, 1, 6, 5) == UINT64_C(0x8334ca452458cfb3),
          "shorter of two best reversals");
    check(rankfold_sample(1, 0, 6, 5) == UINT64_C(0x2f2fe99e9a3d99f0),
          "reverse the entire deck");
}

static void rankwait_cases(void) {
    check(rankwait_sample(1, 4, 1, 8) == UINT64_C(0x08a6160004e51d35),
          "complete at the first tick");
    check(rankwait_sample(1, 3, 6, 5) == UINT64_C(0xa8b09401fb22df63),
          "shortest task at the back");
    check(rankwait_sample(1, 63, 32, 1) == UINT64_C(0xb0ba8f0a05baa2ab),
          "longest task finishes at tick 528");
}

static void pulsepairs_cases(void) {
    check(pulsepairs_sample(1, 0, 1, 1) == UINT64_C(0x08a97b0004e7feab),
          "no pairs in a single zero");
    check(pulsepairs_sample(1, 1, 32, 15) == UINT64_C(0x7876a5cd7689bf13),
          "32 pairs at every lag");
    check(pulsepairs_sample(1, 2, 6, 2) == UINT64_C(0xd30b267490909c62),
          "three aligned pulses at each even lag");
    check(pulsepairs_sample(1, 47, 8, 6) == UINT64_C(0x23ffa4028206187c),
          "no pair at lag two");
}

static void pulsegaps_cases(void) {
    check(pulsegaps_sample(1, 0, 4, 2) == UINT64_C(0xb59572468b1bfc60),
          "every empty site has distance four");
    check(pulsegaps_sample(1, 1, 1, 1) == UINT64_C(0x00000100000001b3),
          "one lit site is its own neighbor");
    check(pulsegaps_sample(1, 47, 8, 6) == UINT64_C(0x1567d3e3bd250a98),
          "the last site reaches the first across the seam");
    check(pulsegaps_sample(1, 2, 32, 15) == UINT64_C(0xed259ba78974d56f),
          "all even sites tie at distance one");
}

static void pulsegroup_cases(void) {
    check(pulsegroup_sample(1, 0, 4, 2) == UINT64_C(0x30b961f8212a420b),
          "five empty block positions");
    check(pulsegroup_sample(1, 1, 5, 5) == UINT64_C(0x55704e798afbba74),
          "one full block position");
    check(pulsegroup_sample(1, 2, 6, 2) == UINT64_C(0xd5c054da11fc6892),
          "two swaps tie at starts two and three");
    check(pulsegroup_sample(1, 47, 8, 6) == UINT64_C(0xc519375bbef140ec),
          "two swaps to start five");
}

static void pulseedits_cases(void) {
    check(pulseedits_sample(1, 1, 5, 5) == UINT64_C(0x08278afb811639df),
          "the only optimal cut precedes all ones");
    check(pulseedits_sample(1, 2, 6, 2) == UINT64_C(0x70dfa0a513fe0bae),
          "three optimal cuts with two edits");
    check(pulseedits_sample(1, 63, 7, 14) == UINT64_C(0x15e5da261486f9f0),
          "two choices to resolve the first inversion");
}

static void pulsetaps_cases(void) {
    check(pulsetaps_sample(1, 0, 4, 2) == UINT64_C(0xf54383a05ace38b1),
          "every tap mask is empty");
    check(pulsetaps_sample(1, 1, 32, 15) == UINT64_C(0x0fd77ddec11816c3),
          "one tap clears the entire word at width 32");
    check(pulsetaps_sample(1, 2, 6, 2) == UINT64_C(0xf794e2795d4132aa),
          "three width-three taps clear the alternating word");
    check(pulsetaps_sample(1, 47, 8, 6) == UINT64_C(0x890a9ef73bb1ebb4),
          "width two leaves only the final pulse");
}

static void pulseways_cases(void) {
    check(pulseways_sample(1, 1, 5, 5) == UINT64_C(0x7bcb47e50816c703),
          "five one-bit choices and no longer alternatives");
    check(pulseways_sample(1, 2, 6, 2) == UINT64_C(0xe0eaa43624015d86),
          "only the full alternating subsequence reaches six");
    check(pulseways_sample(1, 47, 8, 6) == UINT64_C(0x4d4953a89e815aef),
          "twelve length-four subsequences ending in one");
}

static void pulsevote_cases(void) {
    check(pulsevote_sample(1, 1, 1, 1) == UINT64_C(0x000366000002e329),
          "a single site is stable");
    check(pulsevote_sample(1, 2, 32, 15) == UINT64_C(0x5e2e9b62eacf2933),
          "an even alternating ring flips forever");
    check(pulsevote_sample(1, 3, 5, 9) == UINT64_C(0x22b9705478374e05),
          "matching ends stabilize the ring in two rounds");
    check(pulsevote_sample(1, 47, 8, 6) == UINT64_C(0xb53fbcb74ca5528f),
          "isolated pulse disappears in the first round");
}

static void pulsebalance_cases(void) {
    check(pulsebalance_sample(1, 0, 1, 1) == UINT64_C(0x9ffaac085635bc91),
          "one zero has no balanced suffix");
    check(pulsebalance_sample(1, 1, 32, 15) == UINT64_C(0x82db71a601531893),
          "no balanced suffix in thirty-two ones");
    check(pulsebalance_sample(1, 2, 6, 2) == UINT64_C(0xd531b2b5e6925b16),
          "three balanced suffixes at the last position");
    check(pulsebalance_sample(1, 47, 8, 6) == UINT64_C(0xf1952ac3f0c04bdb),
          "the last six bits balance");
}

static void pulsefill_cases(void) {
    check(pulsefill_sample(1, 0, 1, 1) == UINT64_C(0x08a97b0004e7feab),
          "the empty ring stays dark");
    check(pulsefill_sample(1, 1, 32, 15) == UINT64_C(0x0dfe267b973c6a21),
          "a full ring is one run");
    check(pulsefill_sample(1, 2, 6, 2) == UINT64_C(0xd9e8ec9ae32279d5),
          "three gaps close in one round");
    check(pulsefill_sample(1, 47, 8, 6) == UINT64_C(0x0ec50f5ebe740f8d),
          "two runs merge before the last gap closes");
}

static void pulsepack_cases(void) {
    check(pulsepack_sample(1, 0, 1, 1) == UINT64_C(0x08a97a0004e7fcf8),
          "the empty selection is unique");
    check(pulsepack_sample(1, 1, 32, 15) == UINT64_C(0xaf543bf3c1259a81),
          "seventeen ways to pick sixteen ones");
    check(pulsepack_sample(1, 2, 6, 2) == UINT64_C(0x5a11f7faf31c93b5),
          "the isolated ones are all required");
    check(pulsepack_sample(1, 47, 8, 6) == UINT64_C(0x698895a8814095c8),
          "either of the last two pulses can be chosen");
}

static void pulsebands_cases(void) {
    check(pulsebands_sample(1, 0, 1, 1) == UINT64_C(0x08a6160004e51d35),
          "one interval with no set bits");
    check(pulsebands_sample(1, 1, 32, 15) == UINT64_C(0x67a40a061bf225a9),
          "thirty-one length-two intervals with two ones");
    check(pulsebands_sample(1, 2, 6, 2) == UINT64_C(0xab57fda417fe211f),
          "two intervals hold all three pulses");
    check(pulsebands_sample(1, 47, 8, 6) == UINT64_C(0x03c44e8fc196d07c),
          "nine empty intervals span fourteen positions");
}

static void pulseranks_cases(void) {
    check(pulseranks_sample(1, 0, 1, 1) == UINT64_C(0x08a97a0004e7fcf8),
          "one rotation including itself");
    check(pulseranks_sample(1, 1, 32, 15) == UINT64_C(0x262271a91abbbda1),
          "all thirty-two rotations tie");
    check(pulseranks_sample(1, 2, 6, 2) == UINT64_C(0x9c78bc15c9475131),
          "two groups of three equal rotations");
    check(pulseranks_sample(1, 47, 8, 6) == UINT64_C(0x8ba732a1f0828318),
          "the initial rotation is the unique minimum");
}

static void pulsequeue_cases(void) {
    check(pulsequeue_sample(1, 0, 1, 1) == UINT64_C(0x08a97a0004e7fcf8),
          "an idle slot and no arrivals");
    check(pulsequeue_sample(1, 1, 32, 15) == UINT64_C(0x87ee0f1efa1ec829),
          "all thirty-two arrivals remain queued");
    check(pulsequeue_sample(1, 2, 6, 2) == UINT64_C(0xb5dd49ecd824359c),
          "one idle slot and one pending arrival");
    check(pulsequeue_sample(1, 47, 8, 6) == UINT64_C(0xb226dbb61fd7ed31),
          "four idle slots and two queued arrivals");
}

static void pulsemirror_cases(void) {
    check(pulsemirror_sample(1, 0, 1, 1) == UINT64_C(0x08a6160004e51d35),
          "a single zero is a palindrome");
    check(pulsemirror_sample(1, 1, 32, 15) == UINT64_C(0x4fce2267babd88a1),
          "the full prefix and every shorter suffix are palindromes");
    check(pulsemirror_sample(1, 2, 6, 2) == UINT64_C(0x69708d3e5c40d2de),
          "three odd palindromes end at the last position");
    check(pulsemirror_sample(1, 47, 8, 6) == UINT64_C(0x91570b77fe9967e7),
          "the final double pulse has two palindromic suffixes");
}

static void pulsecover_cases(void) {
    check(pulsecover_sample(1, 0, 1, 1) == UINT64_C(0x000366000002e329),
          "no arc is needed on a dark ring");
    check(pulsecover_sample(1, 1, 32, 15) == UINT64_C(0x3eff80845e5ef753),
          "every start covers all pulses in one lap");
    check(pulsecover_sample(1, 2, 6, 2) == UINT64_C(0x1fd70fd3b90765a5),
          "three shortest arcs of length five cover three pulses");
    check(pulsecover_sample(1, 47, 8, 6) == UINT64_C(0x71c0a6dd8586b046),
          "only one adjacent pair of pulses");
}

static void pulsebrackets_cases(void) {
    check(pulsebrackets_sample(1, 0, 1, 1) == UINT64_C(0x08a97b0004e7feab),
          "a close without an open");
    check(pulsebrackets_sample(1, 1, 32, 15) == UINT64_C(0x640f97231a7c5da1),
          "none of the open brackets close");
    check(pulsebrackets_sample(1, 2, 6, 2) == UINT64_C(0xda0ab809b13ae4bb),
          "two consecutive pairs end one bit before the end");
    check(pulsebrackets_sample(1, 47, 8, 6) == UINT64_C(0xb2a9150e54fb929f),
          "only the first open bracket closes");
}

static void pulsepaths_cases(void) {
    check(pulsepaths_sample(1, 0, 1, 1) == UINT64_C(0x08a6160004e51d35),
          "landing on a zero costs one");
    check(pulsepaths_sample(1, 1, 32, 15) == UINT64_C(0xd8b75001a662a7df),
          "eleven placements of the two-step jump");
    check(pulsepaths_sample(1, 2, 6, 2) == UINT64_C(0x8ef687150ed9904f),
          "only one cheapest route to the final one");
    check(pulsepaths_sample(1, 47, 8, 6) == UINT64_C(0x8de50402b9bfb7cd),
          "three routes share the minimum toll of four");
}

static void pulserain_cases(void) {
    check(pulserain_sample(1, 0, 1, 1) == UINT64_C(0x000366000002e329),
          "a single descent traps no water");
    check(pulserain_sample(1, 1, 32, 15) == UINT64_C(0x13042070dbb78d21),
          "an uphill path traps no water");
    check(pulserain_sample(1, 2, 6, 2) == UINT64_C(0x10a25f9dad4f03cd),
          "three separate unit depressions");
    check(pulserain_sample(1, 47, 8, 6) == UINT64_C(0xb9ac0815e167679c),
          "the last rise adds three units of water");
}

static void pulsewords_cases(void) {
    check(pulsewords_sample(1, 0, 1, 1) == UINT64_C(0x08a6160004e51d35),
          "one single-letter word");
    check(pulsewords_sample(1, 1, 32, 15) == UINT64_C(0x77177f49c2dd596e),
          "only the whole signal occurs just once at its length");
    check(pulsewords_sample(1, 2, 6, 2) == UINT64_C(0x3309cf30b4694133),
          "only one of the two length-four words occurs once");
    check(pulsewords_sample(1, 47, 8, 6) == UINT64_C(0x5a88f33462e97d3f),
          "all five length-four words are different");
}

static void pulsetraffic_cases(void) {
    check(pulsetraffic_sample(1, 0, 1, 1) == UINT64_C(0x9ffaac085635bc91),
          "a stationary space");
    check(pulsetraffic_sample(1, 1, 32, 15) == UINT64_C(0x38596bc28fd738c9),
          "no spaces to move into");
    check(pulsetraffic_sample(1, 3, 10, 7) == UINT64_C(0x7b326813b7e835bb),
          "parallel swaps on alternating bits");
    check(pulsetraffic_sample(1, 63, 32, 9) == UINT64_C(0x1c5a795f44df2d6e),
          "queues merge before clearing");
}

static void pulseholds_cases(void) {
    check(pulseholds_sample(1, 0, 32, 1) == UINT64_C(0xf3ddc30c867ffb61),
          "all windows tie at zero");
    check(pulseholds_sample(1, 1, 5, 15) == UINT64_C(0xc2ac7869e03a832e),
          "shift register fills on the last sample");
    check(pulseholds_sample(1, 2, 11, 2) == UINT64_C(0xfbbfa6ab61e3f7c0),
          "alternating window levels");
    check(pulseholds_sample(1, 63, 32, 14) == UINT64_C(0x6aba9d01d20464e8),
          "tied long holds");
}

static void pulseunique_cases(void) {
    check(pulseunique_sample(1, 1, 1, 1) == UINT64_C(0x000365000002e176),
          "one nonempty subsequence");
    check(pulseunique_sample(1, 0, 32, 1) == UINT64_C(0x0601d1b04864b951),
          "one distinct word per length");
    check(pulseunique_sample(1, 3, 12, 5) == UINT64_C(0x066de2b96e382455),
          "alternating extensions");
    check(pulseunique_sample(1, 63, 32, 9) == UINT64_C(0x6836b30d60351b96),
          "repeated words of mixed lengths");
}

static void pulseruns_cases(void) {
    check(pulseruns_sample(1, 0, 1, 15) == UINT64_C(0x08a97a0004e7fcf8),
          "one run without edits");
    check(pulseruns_sample(1, 1, 8, 9) == UINT64_C(0xdf68c47860d0c63c),
          "two closest alternating targets");
    check(pulseruns_sample(1, 2, 7, 1) == UINT64_C(0xab89903f9ce60aff),
          "seven runs already present");
    check(pulseruns_sample(1, 63, 32, 9) == UINT64_C(0x80e086b2e97062d1),
          "ties across different run boundaries");
}

static void pulseperms_cases(void) {
    check(pulseperms_sample(1, 1, 32, 2) == UINT64_C(0x3f61a84c831c4941),
          "a strictly decreasing permutation");
    check(pulseperms_sample(1, 0, 32, 14) == UINT64_C(0x3af96a2af3917d21),
          "a strictly increasing permutation");
    check(pulseperms_sample(1, 2, 4, 5) == UINT64_C(0xd7a556a0e9fc9423),
          "sixteen alternating permutations");
    check(pulseperms_sample(1, 3, 32, 1) == UINT64_C(0x3be308fced9cb697),
          "alternating counts wrap at 64 bits");
}

static void pulsesource_cases(void) {
    check(pulsesource_sample(1, 0, 32, 1) == UINT64_C(0x1ef1037dcda3cc01),
          "unique dark source per interval");
    check(pulsesource_sample(1, 1, 7, 15) == UINT64_C(0x31631348817be7b3),
          "no adjacent dark sites");
    check(pulsesource_sample(1, 2, 3, 7) == UINT64_C(0xfb3db40889301b7f),
          "impossible isolated light between zeros");
    check(pulsesource_sample(1, 63, 32, 9) == UINT64_C(0x7f4f7f75cab2f07e),
          "independent runs between forced endpoints");
}

static void pulseperiods_cases(void) {
    check(pulseperiods_sample(1, 0, 1, 2) == UINT64_C(0x08a6150004e51b82),
          "empty proper border set");
    check(pulseperiods_sample(1, 1, 32, 14) == UINT64_C(0x07516c816916b401),
          "every shorter prefix is a border");
    check(pulseperiods_sample(1, 2, 13, 2) == UINT64_C(0x0630c02de3406704),
          "period need not divide length");
    check(pulseperiods_sample(1, 63, 32, 9) == UINT64_C(0xff20e1ae68e88266),
          "border fallback after mismatch");
}

static void pulsereserve_cases(void) {
    check(pulsereserve_sample(1, 0, 32, 1) == UINT64_C(0x0e734418647de181),
          "a shortfall on every step");
    check(pulsereserve_sample(1, 1, 7, 15) == UINT64_C(0xbdb26ea7fe53b262),
          "surplus throughout");
    check(pulsereserve_sample(1, 2, 13, 9) == UINT64_C(0xc24b1a73bc7d7487),
          "first step or seam shortage");
    check(pulsereserve_sample(1, 63, 32, 5) == UINT64_C(0xd6d67255aa4cbb5b),
          "lowest supply across cyclic starts");
}

static void pulseflips_cases(void) {
    check(pulseflips_sample(1, 1, 1, 14) == UINT64_C(0x00000100000001b3),
          "the single bit must be inverted");
    check(pulseflips_sample(1, 1, 32, 1) == UINT64_C(0x973e3796f7d9df41),
          "every singleton is optimal");
    check(pulseflips_sample(1, 0, 32, 15) == UINT64_C(0xe336210804f61e01),
          "invert the entire dark signal");
    check(pulseflips_sample(1, 2, 31, 9) == UINT64_C(0x99e155508db8cf23),
          "tied intervals at alternating sites");
}

static void pulsechains_cases(void) {
    check(pulsechains_sample(1, 0, 32, 1) == UINT64_C(0xfa50643154247f01),
          "only single tiles fit");
    check(pulsechains_sample(1, 3, 2, 1) == UINT64_C(0xa0017708563b8130),
          "one optional domino");
    check(pulsechains_sample(1, 2, 32, 14) == UINT64_C(0xd339a69131700bf9),
          "one uninterrupted alternating chain");
    check(pulsechains_sample(1, 63, 32, 9) == UINT64_C(0xffbba3c725f2ffd5),
          "independent choices across equal neighbors");
}

static void pulseislands_cases(void) {
    check(pulseislands_sample(1, 1, 1, 9) == UINT64_C(0x0000000000000000),
          "empty signal after deletion");
    check(pulseislands_sample(1, 1, 32, 2) == UINT64_C(0x04816d052dc66ca1),
          "shorten one uninterrupted island");
    check(pulseislands_sample(1, 3, 9, 14) == UINT64_C(0xa6bbcc5f3874df95),
          "remove a peak or join two islands");
    check(pulseislands_sample(1, 63, 32, 9) == UINT64_C(0xdd5e22c22f421ce5),
          "competing islands on both sides");
}

static void pulselevels_cases(void) {
    check(pulselevels_sample(1, 0, 1, 5) == UINT64_C(0x08a6150004e51b82),
          "one descending step");
    check(pulselevels_sample(1, 1, 32, 14) == UINT64_C(0xd75928ce9ea2f8f1),
          "all levels distinct");
    check(pulselevels_sample(1, 2, 32, 9) == UINT64_C(0xf06860a9180e98e1),
          "two repeatedly visited heights");
    check(pulselevels_sample(1, 63, 32, 9) == UINT64_C(0x86e1cc2be2c4439a),
          "returns on both sides of the origin");
}

static void pulsemedians_cases(void) {
    check(pulsemedians_sample(1, 0, 32, 1) == UINT64_C(0xa69356586f394e61),
          "no demand leaves every site optimal");
    check(pulsemedians_sample(1, 1, 32, 15) == UINT64_C(0x39025bc42a6a7bc1),
          "two central sites share the optimum");
    check(pulsemedians_sample(1, 2, 8, 4) == UINT64_C(0x73300fb260bad2a7),
          "three choices across the median gap");
    check(pulsemedians_sample(1, 63, 31, 10) == UINT64_C(0x12e6aae19aea6649),
          "unevenly spaced service sites");
}

static void pulsereverse_cases(void) {
    check(pulsereverse_sample(1, 0, 1, 1) == UINT64_C(0x08a6160004e51d35),
          "one trivial reversal");
    check(pulsereverse_sample(1, 1, 32, 15) == UINT64_C(0x94d55d20516be5e1),
          "all reversals leave the signal unchanged");
    check(pulsereverse_sample(1, 2, 9, 4) == UINT64_C(0x81375321f88e7751),
          "matching ends duplicate shorter reversals");
    check(pulsereverse_sample(1, 63, 32, 10) == UINT64_C(0x6fdbe91f4e05b2ea),
          "distinct reversed spans at full width");
}

static void pulsevanish_cases(void) {
    check(pulsevanish_sample(1, 0, 32, 1) == UINT64_C(0x0676a88143b1e991),
          "every even suffix cancels");
    check(pulsevanish_sample(1, 1, 1, 15) == UINT64_C(0x0000000000000000),
          "one unpaired bit");
    check(pulsevanish_sample(1, 3, 32, 10) == UINT64_C(0x991534379f871041),
          "no equal adjacent pair");
    check(pulsevanish_sample(1, 63, 32, 4) == UINT64_C(0x9453564bd3625f49),
          "nested cancellations");
}

static void pulsebursts_cases(void) {
    check(pulsebursts_sample(1, 0, 32, 1) == UINT64_C(0xe7487b0aabc38181),
          "no odd burst possible");
    check(pulsebursts_sample(1, 1, 32, 15) == UINT64_C(0x630b8dca8af5f028),
          "compositions into odd parts");
    check(pulsebursts_sample(1, 2, 9, 4) == UINT64_C(0x2023301e3d76c1cb),
          "several cuts in the same dark gap");
    check(pulsebursts_sample(1, 63, 32, 10) == UINT64_C(0x249cd26fb034e911),
          "pieces of unequal width");
}

static void pulsetowers_cases(void) {
    check(pulsetowers_sample(1, 0, 32, 1) == UINT64_C(0xc9e31c4c1d3547c1),
          "all equal heights see each other");
    check(pulsetowers_sample(1, 1, 5, 15) == UINT64_C(0x1865f0dc3918068c),
          "strictly rising heights");
    check(pulsetowers_sample(1, 3, 17, 10) == UINT64_C(0xb488b7fcea851fd4),
          "alternating high towers and gaps");
    check(pulsetowers_sample(1, 63, 32, 4) == UINT64_C(0xf68c47261b0e2652),
          "distant towers across an uneven skyline");
}

static void pulsespray_cases(void) {
    check(pulsespray_sample(1, 0, 32, 1) == UINT64_C(0x1d567e2f989bc9a1),
          "only individual nozzles");
    check(pulsespray_sample(1, 1, 32, 15) == UINT64_C(0x8ce1d9111d4d31f0),
          "seven nozzles at full reach");
    check(pulsespray_sample(1, 2, 5, 4) == UINT64_C(0xd532f90e148a3257),
          "overlapping sprays at opposite ends");
    check(pulsespray_sample(1, 63, 32, 4) == UINT64_C(0x442699bf75c2ef60),
          "isolated dry sites require local spray");
}

static void pulseparts_cases(void) {
    check(pulseparts_sample(1, 0, 7, 5) == UINT64_C(0x897c124a56424b23),
          "no partition without a one");
    check(pulseparts_sample(1, 1, 32, 5) == UINT64_C(0x3af7dfebbee9f221),
          "every gap is forced");
    check(pulseparts_sample(1, 2, 9, 14) == UINT64_C(0x6817589f7371453f),
          "two choices per internal gap");
    check(pulseparts_sample(1, 63, 32, 5) == UINT64_C(0x7aad5b56a9d0cff2),
          "variable gap offsets");
}

static void pulsedistance_cases(void) {
    check(pulsedistance_sample(1, 1, 32, 2) == UINT64_C(0x640f97231a7c5da1),
          "all windows identical");
    check(pulsedistance_sample(1, 0, 1, 14) == UINT64_C(0x08a97b0004e7feab),
          "no pair of windows");
    check(pulsedistance_sample(1, 2, 8, 2) == UINT64_C(0xda4b294dea16b2c1),
          "opposite phases differ everywhere");
    check(pulsedistance_sample(1, 63, 32, 9) == UINT64_C(0xd85de5fb15f6cbc3),
          "weighted differences in overlapping windows");
}

static void pulselanes_cases(void) {
    check(pulselanes_sample(1, 0, 32, 5) == UINT64_C(0x9e0041b7dece6d61),
          "all lanes start with zero");
    check(pulselanes_sample(1, 1, 32, 2) == UINT64_C(0x235ab270ddf29741),
          "all lanes start with one");
    check(pulselanes_sample(1, 2, 32, 5) == UINT64_C(0x53daf66bb1afd541),
          "one reusable lane");
    check(pulselanes_sample(1, 63, 32, 9) == UINT64_C(0x66553e34b151ad86),
          "opposing excesses");
}

static void pulsemissing_cases(void) {
    check(pulsemissing_sample(1, 0, 1, 2) == UINT64_C(0x08a6160004e51d35),
          "missing single one");
    check(pulsemissing_sample(1, 1, 32, 14) == UINT64_C(0x94d55d20516be5e1),
          "missing single zero");
    check(pulsemissing_sample(1, 2, 32, 2) == UINT64_C(0x7febcddcd7fcc921),
          "all words through length sixteen");
    check(pulsemissing_sample(1, 63, 32, 9) == UINT64_C(0x1d521c29fa2f3fa7),
          "tied shortest absent words");
}

static void pulseresidue_cases(void) {
    check(pulseresidue_sample(1, 0, 32, 5) == UINT64_C(0xd3e0c64f4cbde381),
          "all zero suffixes");
    check(pulseresidue_sample(1, 1, 32, 5) == UINT64_C(0x4f8bbaa54882afc5),
          "one runs divisible every third bit");
    check(pulseresidue_sample(1, 2, 3, 5) == UINT64_C(0x445a745cfa50e93e),
          "single zero after a remainder change");
    check(pulseresidue_sample(1, 63, 32, 9) == UINT64_C(0x2a1da382d5214625),
          "multiple equal normalized residues");
}

static void pulsecycles_cases(void) {
    check(pulsecycles_sample(1, 0, 32, 1) == UINT64_C(0x3037419c1ee8ce01),
          "identity has singleton cycles");
    check(pulsecycles_sample(1, 3, 2, 14) == UINT64_C(0x08a6130004e5181c),
          "one transposition");
    check(pulsecycles_sample(1, 2, 13, 2) == UINT64_C(0x968a1afa6e3b599c),
          "stable order with repeated bits");
    check(pulsecycles_sample(1, 63, 32, 9) == UINT64_C(0x87b3460763ff6b1f),
          "distinct components in a stable partition");
}

static void pulsewalls_cases(void) {
    check(pulsewalls_sample(1, 0, 32, 1) == UINT64_C(0x7f190c7458ae92b1),
          "all 528 intervals have zero area");
    check(pulsewalls_sample(1, 1, 32, 15) == UINT64_C(0xe74e5f6f3a2bb991),
          "two rectangles of area 272");
    check(pulsewalls_sample(1, 2, 6, 2) == UINT64_C(0x530379d94fe1ff61),
          "three isolated unit bars");
    check(pulsewalls_sample(1, 6, 8, 8) == UINT64_C(0x961be0c8a2834b7a),
          "two longest runs give four best rectangles");
}

static void pulsetriples_cases(void) {
    check(pulsetriples_sample(1, 0, 1, 1) == UINT64_C(0x08a97b0004e7feab),
          "singleton has no midpoint");
    check(pulsetriples_sample(1, 1, 32, 15) == UINT64_C(0x640f97231a7c5da1),
          "constant endpoints match the center");
    check(pulsetriples_sample(1, 2, 32, 2) == UINT64_C(0x9baf7825c5684ed9),
          "odd radii through fifteen");
    check(pulsetriples_sample(1, 32, 8, 8) == UINT64_C(0xf4072d7b6971edd8),
          "three triples around the single zero");
}

static void pulseweave_cases(void) {
    check(pulseweave_sample(1, 0, 1, 1) == UINT64_C(0x08a97a0004e7fcf8),
          "one bit is already alternating");
    check(pulseweave_sample(1, 1, 32, 15) == UINT64_C(0x3310016b4eb00d26),
          "no alternating target after the first pair");
    check(pulseweave_sample(1, 2, 6, 2) == UINT64_C(0x71b7acd5cfd427d6),
          "only one target needs no swaps");
    check(pulseweave_sample(1, 12, 8, 8) == UINT64_C(0x4c7adac61d10e02b),
          "both alternating orders cost three swaps");
}

static void pulsehalves_cases(void) {
    check(pulsehalves_sample(1, 0, 32, 1) == UINT64_C(0xe7487b0aabc38181),
          "zero stays at zero");
    check(pulsehalves_sample(1, 1, 32, 15) == UINT64_C(0xfc4a4013e6242d84),
          "carry into bit thirty-two");
    check(pulsehalves_sample(1, 2, 6, 2) == UINT64_C(0x789b7e801e4bb495),
          "twenty-one needs three additions");
    check(pulsehalves_sample(1, 47, 8, 6) == UINT64_C(0xb0815e4e87af7a70),
          "leading zeros before the first power of two");
}

static void pulsebreaks_cases(void) {
    check(pulsebreaks_sample(1, 0, 1, 1) == UINT64_C(0x08a97b0004e7feab),
          "a single zero needs no edit");
    check(pulsebreaks_sample(1, 1, 32, 15) == UINT64_C(0x305706122ebda48a),
          "ten or eight edits in a constant signal");
    check(pulsebreaks_sample(1, 2, 6, 2) == UINT64_C(0x131b8ddb69d8766e),
          "alternating bits meet both limits");
    check(pulsebreaks_sample(1, 15, 8, 8) == UINT64_C(0x87a311301d0c7dab),
          "six equal bits split with two edits or one");
}

static void pulseindex_cases(void) {
    check(pulseindex_sample(1, 0, 1, 1) == UINT64_C(0x08a97a0004e7fcf8),
          "one word with no set bits");
    check(pulseindex_sample(1, 1, 32, 15) == UINT64_C(0xacfe5db48da1aa21),
          "all ones always has rank zero");
    check(pulseindex_sample(1, 2, 6, 2) == UINT64_C(0x4c246485e9e736cf),
          "rank five among twenty balanced words");
    check(pulseindex_sample(1, 5, 8, 8) == UINT64_C(0x9353e977e1d2f8f7),
          "rank nineteen among seventy balanced words");
}

void test_kernels(void) {
    parsers();
    codecs();
    crypto();
    frames();
    routing();
    documents();
    collections();
    input_streams();
    split_frames();
    suite_cases();
    states();
    access_cases();
    quota_cases();
    boundary_cases();
    checksum_splits();
    exchange_cases();
    profile_cases();
    numbers_cases();
    draws_cases();
    sequences_cases();
    octets_cases();
    buffers_cases();
    fields_cases();
    paths_cases();
    indices_cases();
    dispatch_cases();
    subnet_cases();
    queue_cases();
    record_cases();
    lzblock_cases();
    reply_cases();
    h2out_cases();
    socketout_cases();
    journal_cases();
    branches_cases();
    alarms_cases();
    names_cases();
    addresses_cases();
    prefixes_cases();
    markup_cases();
    pages_cases();
    atoms_cases();
    settings_cases();
    derivations_cases();
    emission_cases();
    ports_cases();
    partitions_cases();
    pumps_cases();
    replies_cases();
    prefaces_cases();
    csvrows_cases();
    respin_cases();
    vacancies_cases();
    rangefills_cases();
    renewals_cases();
    pointers_cases();
    backrefs_cases();
    continuations_cases();
    adlercuts_cases();
    keyblocks_cases();
    logtails_cases();
    srvwindows_cases();
    pageorder_cases();
    nestcuts_cases();
    dnsheads_cases();
    dotquads_cases();
    slidemoves_cases();
    fileviews_cases();
    zipweights_cases();
    objectkeys_cases();
    argviews_cases();
    clocksteps_cases();
    fusedmaps_cases();
    hexfields_cases();
    utfstrides_cases();
    configout_cases();
    byteorder_cases();
    signedcuts_cases();
    ringrelay_cases();
    sxoffsets_cases();
    intties_cases();
    drawlimits_cases();
    leasehits_cases();
    activetags_cases();
    timejoins_cases();
    ticketmoves_cases();
    runpairs_cases();
    lineitems_cases();
    sweepends_cases();
    livekeys_cases();
    bytestuff_cases();
    pathstack_cases();
    wraplines_cases();
    schedslots_cases();
    beacons_cases();
    medians_cases();
    frontkeys_cases();
    deltapack_cases();
    reachsets_cases();
    jobpaths_cases();
    rimwalk_cases();
    bagvalues_cases();
    rectcover_cases();
    skyline_cases();
    minkeys_cases();
    borders_cases();
    rises_cases();
    catchment_cases();
    triads_cases();
    islands_cases();
    mirrors_cases();
    alltokens_cases();
    heatwait_cases();
    bracketmap_cases();
    squaremap_cases();
    paircost_cases();
    sharedruns_cases();
    hopcount_cases();
    dialgaps_cases();
    sumspans_cases();
    gridways_cases();
    ringlife_cases();
    movefront_cases();
    zigrows_cases();
    teamgap_cases();
    linecover_cases();
    pricebars_cases();
    boxblurs_cases();
    quadloops_cases();
    commonseq_cases();
    swappairs_cases();
    spinloads_cases();
    editrows_cases();
    shoremap_cases();
    palparts_cases();
    ropejoins_cases();
    nextkeys_cases();
    majorities_cases();
    fuelstarts_cases();
    lightmap_cases();
    codeways_cases();
    wirecost_cases();
    coinmiss_cases();
    elbows_cases();
    toleruns_cases();
    seamcost_cases();
    ringpicks_cases();
    orbitlens_cases();
    boatloads_cases();
    bookslots_cases();
    tileways_cases();
    wildhits_cases();
    stockfees_cases();
    onebreak_cases();
    turnruns_cases();
    triswap_cases();
    burstlast_cases();
    cutnodes_cases();
    freshspan_cases();
    shortjobs_cases();
    townhall_cases();
    rectpins_cases();
    queenview_cases();
    rowcover_cases();
    hillpaths_cases();
    drybasins_cases();
    treedists_cases();
    treeguests_cases();
    leafcode_cases();
    subshades_cases();
    gatewalk_cases();
    treecover_cases();
    shorttags_cases();
    spellways_cases();
    gramcost_cases();
    tandems_cases();
    blockerase_cases();
    wordranks_cases();
    boxloads_cases();
    jumpcost_cases();
    endpicks_cases();
    candyrows_cases();
    changebags_cases();
    firstbloom_cases();
    peelpoints_cases();
    farwalk_cases();
    midpairs_cases();
    halftri_cases();
    trimarea_cases();
    skipstop_cases();
    deckalign_cases();
    deckruns_cases();
    cardblocks_cases();
    flipdeck_cases();
    gapjoins_cases();
    sightlines_cases();
    rollcost_cases();
    rangetree_cases();
    swapsort_cases();
    sortcuts_cases();
    ranktrios_cases();
    drawring_cases();
    bubblework_cases();
    stackdeal_cases();
    cardmex_cases();
    rankleaps_cases();
    tradegain_cases();
    deckends_cases();
    deckfloor_cases();
    trickplay_cases();
    pairarcs_cases();
    rankriffle_cases();
    deckbalance_cases();
    deckorbit_cases();
    knockout_cases();
    deckpark_cases();
    dropwave_cases();
    deckmerge_cases();
    rankfold_cases();
    rankwait_cases();
    pulsepairs_cases();
    pulsegaps_cases();
    pulsegroup_cases();
    pulseedits_cases();
    pulsetaps_cases();
    pulseways_cases();
    pulsevote_cases();
    pulsebalance_cases();
    pulsefill_cases();
    pulsepack_cases();
    pulsebands_cases();
    pulseranks_cases();
    pulsequeue_cases();
    pulsemirror_cases();
    pulsecover_cases();
    pulsebrackets_cases();
    pulsepaths_cases();
    pulserain_cases();
    pulsewords_cases();
    pulsetraffic_cases();
    pulseholds_cases();
    pulseunique_cases();
    pulseruns_cases();
    pulseperms_cases();
    pulsesource_cases();
    pulseperiods_cases();
    pulsereserve_cases();
    pulseflips_cases();
    pulsechains_cases();
    pulseislands_cases();
    pulselevels_cases();
    pulsemedians_cases();
    pulsereverse_cases();
    pulsevanish_cases();
    pulsebursts_cases();
    pulsetowers_cases();
    pulsespray_cases();
    pulseparts_cases();
    pulsedistance_cases();
    pulselanes_cases();
    pulsemissing_cases();
    pulseresidue_cases();
    pulsecycles_cases();
    pulsewalls_cases();
    pulsetriples_cases();
    pulseweave_cases();
    pulsehalves_cases();
    pulsebreaks_cases();
    pulseindex_cases();
}
