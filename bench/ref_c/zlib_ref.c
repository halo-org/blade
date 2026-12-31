/* gcc -O3 bench/ref_c/zlib_ref.c -lz -o /tmp/zlib_ref
   Pass --dump DIR to save matching inputs and raw RFC 1951 streams. */
#define _POSIX_C_SOURCE 200809L
#include "bench.h"
#include "timer.h"
#include <zlib.h>

enum { max_size = 1024 * 1024, samples = 5, level = 6 };
static unsigned char input[max_size], decoded[max_size], encoded[2 * max_size];

static void corpus(const char *kind, unsigned size) {
    uint64_t seed = 1;
    if (!strcmp(kind, "binary")) {
        for (unsigned i = 0; i < size; ++i) input[i] = (unsigned char)random64(&seed);
    } else if (!strcmp(kind, "text")) {
        static const char *const words[] = {
            "the ", "local ", "weather ", "station ", "records ", "a ", "change ",
            "in ", "wind ", "speed ", "before ", "sunrise.\n", "at ", "noon.\n"
        };
        for (unsigned i = 0; i < size;) {
            const char *word = words[random64(&seed) % (sizeof words / sizeof words[0])];
            size_t n = strlen(word);
            if (n > size - i) n = size - i;
            memcpy(input + i, word, n);
            i += n;
        }
    } else {
        /* Pad the array with JSON whitespace instead of truncating a record. */
        unsigned pos = 1;
        input[0] = '[';
        for (unsigned id = 0; size - pos >= 80; ++id) {
            unsigned r = (unsigned)random64(&seed);
            int n = snprintf((char *)input + pos, size - pos,
                             "%s{\"id\":%u,\"station\":%u,\"speed\":%u,\"active\":%s}\n",
                             id ? "," : "", id, r % 32, (r >> 8) % 100,
                             r & 128 ? "true" : "false");
            check(n > 0 && n < 80, "invalid JSON record");
            pos += n;
        }
        input[pos++] = ']';
        memset(input + pos, ' ', size - pos);
    }
}

/* Include stream creation and teardown for each independent buffer. */
static unsigned pack(unsigned size) {
    z_stream s = {0};
    check(deflateInit2(&s, level, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) == Z_OK,
          "deflate init failed");
    s.next_in = input;
    s.avail_in = size;
    s.next_out = encoded;
    s.avail_out = sizeof encoded;
    check(deflate(&s, Z_FINISH) == Z_STREAM_END && !s.avail_in, "deflate failed");
    unsigned len = s.total_out;
    check(deflateEnd(&s) == Z_OK, "deflate end failed");
    return len;
}

static void unpack(unsigned size, unsigned len) {
    z_stream s = {0};
    check(inflateInit2(&s, -MAX_WBITS) == Z_OK, "inflate init failed");
    s.next_in = encoded;
    s.avail_in = len;
    s.next_out = decoded;
    s.avail_out = size;
    check(inflate(&s, Z_FINISH) == Z_STREAM_END && !s.avail_in && !s.avail_out,
          "inflate failed");
    check(inflateEnd(&s) == Z_OK, "inflate end failed");
}

static void dump(const char *dir, const char *kind, unsigned size, const char *suffix,
                 const unsigned char *data, unsigned len) {
    char path[4096];
    int n = snprintf(path, sizeof path, "%s/%s-%u.%s", dir, kind, size, suffix);
    check(n > 0 && (size_t)n < sizeof path, "output path too long");
    FILE *f = fopen(path, "wb");
    check(f && fwrite(data, 1, len, f) == len && !fclose(f), "cannot write corpus");
}

static void measure(const char *kind, unsigned size, const char *dir) {
    corpus(kind, size);
    unsigned len = pack(size);
    unpack(size, len);
    check(!memcmp(input, decoded, size), "warmup round trip failed");
    if (dir) {
        dump(dir, kind, size, "raw", input, size);
        dump(dir, kind, size, "deflate", encoded, len);
    }

    /* Each sample processes 1 MiB. Both rates count uncompressed bytes. */
    uint64_t def[samples], inf[samples];
    for (int i = 0; i < samples; ++i) {
        uint64_t start = now_ns();
        for (unsigned j = 0; j < max_size / size; ++j)
            check(pack(size) == len, "compressed length changed");
        uint64_t mid = now_ns();
        for (unsigned j = 0; j < max_size / size; ++j) unpack(size, len);
        def[i] = mid - start;
        inf[i] = now_ns() - mid;
        check(!memcmp(input, decoded, size), "round trip failed");
    }
    printf("{\"corpus\":\"%s\",\"bytes\":%u,\"compressed_bytes\":%u,\"crc32\":\"%08lx\","
           "\"deflate_MB_s\":%.6f,\"inflate_MB_s\":%.6f}", kind, size, len,
           (unsigned long)crc32(0, input, size), max_size / (1000 * median_ms(def, samples)),
           max_size / (1000 * median_ms(inf, samples)));
}

int main(int argc, char **argv) {
    check(argc == 1 || (argc == 3 && !strcmp(argv[1], "--dump")),
          "usage: zlib_ref [--dump DIR]");
    const char *kinds[] = {"text", "json", "binary"};
    printf("{\"version\":\"%s\",\"format\":\"raw\",\"level\":%d,\"samples\":%d,\"rows\":[\n",
           zlibVersion(), level, samples);
    for (unsigned k = 0; k < sizeof kinds / sizeof kinds[0]; ++k) {
        for (unsigned size = 65536; size <= max_size; size *= 4) {
            if (k || size != 65536) printf(",\n");
            measure(kinds[k], size, argc == 3 ? argv[2] : NULL);
        }
    }
    puts("\n]}");
    check(!ferror(stdout) && !fflush(stdout), "cannot write libz report");
}
