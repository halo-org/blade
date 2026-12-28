#include "reference.h"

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

void test_kernels(void) {
    parsers();
    codecs();
    crypto();
}
