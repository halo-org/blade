#include "../sha256.c"
#include "cases.h"

static void vector(const char *msg, const char *expected) {
    char hex[65];
    sha256(digest, (const uint8_t *)msg, strlen(msg));
    for (int i = 0; i < 8; ++i) snprintf(hex + i * 8, 9, "%08x", digest[i]);
    check(!strcmp(hex, expected), "SHA-256 test vector");
}

static void message(const uint8_t *msg, uint32_t n) {
    uint32_t range[] = {(uint32_t)(msg - input), n};
    check(range[0] < 64, "message offset");
    feed(range, sizeof range);
    feed(msg, n);
    sha256(digest, msg, n);
    complete(digest, sizeof digest);
}

int main(int argc, char **argv) {
    begin_cases(argc, argv);
    vector("", "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    vector("abc", "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    const char two_blocks[] = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    vector(two_blocks, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");

    /* Known answers for runs of 'a', checked independently with hashlib.
       Exercise both sides of the length-field and block boundaries. */
    static const struct { size_t n; const char *hex; } cases[] = {
        {55, "9f4390f8d30c2dd92ec9f095b65e2b9ae9b0a925a5258e241c9f1e910f734318"},
        {56, "b35439a4ac6f0948b6d6f9e3c6af0f5f590ce20f1bde7090ef7970686ec6738a"},
        {63, "7d3e74a05d7db15bce4ad9ec0658ea98e3f06eeecf16b4c6fff2da457ddc2f34"},
        {64, "ffe054fe7ae0cb6dc65c3af9b61d5209f439851db43d0ba5997337df154668eb"},
        {65, "635361c48bb9eab14198e76ea8ab7f1a41685d6ad62aa9146d301d4f17eb0ae0"},
        {119, "31eba51c313a5c08226adf18d4a359cfdfd8d2e816b13f4af952f7ea6584dcfb"},
        {120, "2f3d335432c70b580af0e8e1b3674a7c020d683aa5f73aaaedfdc55af904c21c"},
        {127, "c57e9278af78fa3cab38667bef4ce29d783787a2f731d4e12200270f0c32320a"},
        {128, "6836cf13bac400e9105071cd6af47084dfacad4e5e302c94bfed24e013afb73e"},
        {129, "c12cb024a2e5551cca0e08fce8f1c5e314555cc3fef6329ee994a3db752166ae"},
        {191, "311834ddbafe20677dddbf9f4beb2b5b0b9e6ee97dddb70fce4e8f62c1b7518d"},
        {192, "7cee24628d290c16183532716cc5a8a889bc951b4b0a1507c32b8e29cee01052"},
        {193, "33f93a9879ef18f9779150b2dbace6f8cc17b29e1af6be4e1048fc647489f1c2"},
        {4097, "4e369b5618643c3abddd027b650bfa54810be3b418028a7c9d82299a59d008e8"},
        {1000000, "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0"},
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        memset(input, 'a', cases[i].n);
        input[cases[i].n] = 0;
        vector((const char *)input, cases[i].hex);
    }

    /* The benchmark entry point is fixed at 64 MiB. Compare all eight
       output words, not just the two reported by the timing harness. */
    enum { span = 4097 };
    uint64_t seed = 101;
    memset(input, 0, sizeof input);
    for (int i = 0; i < span; ++i) {
        input[i] = (uint8_t)random64(&seed);
        input[size - 1 - i] = (uint8_t)random64(&seed);
    }
    feed(input, span);
    feed(input + size - span, span);
    run();
    complete(digest, sizeof digest);
    /* Compare all eight words for binary messages at every possible
       padding offset, with non-aligned starts in the C implementation. */
    const uint32_t longer[] = {511, 512, 513, 4095, 4096, 4097, 8191, 8192, 8193};
    for (unsigned mode = 0; mode < 5; ++mode) {
        for (unsigned i = 0; i < 258 + sizeof longer / sizeof *longer; ++i) {
            uint32_t n = i < 258 ? i : longer[i - 258];
            uint8_t *msg = input + i % 64;
            for (unsigned j = 0; j < n; ++j) {
                uint8_t patterns[] = {0, 255, 'a', (uint8_t)j, (uint8_t)random64(&seed)};
                msg[j] = patterns[mode];
            }
            message(msg, n);
        }
    }
    /* Sweep every prefix length at aligned and unaligned addresses. */
    const unsigned starts[] = {0, 1, 31, 63};
    for (unsigned j = 0; j < 1024 + 63; ++j) input[j] = (uint8_t)random64(&seed);
    for (unsigned i = 0; i < sizeof starts / sizeof *starts; ++i)
        for (uint32_t n = 1; n <= 1024; ++n) message(input + starts[i], n);
    /* Cross the length-field cliff and block boundary at every possible
       starting alignment, including the transition over a page. */
    const unsigned blocks[] = {4, 63, 255};
    const unsigned tails[] = {0, 55, 56, 63, 64, 65};
    for (unsigned i = 0; i < 16512; ++i) input[i] = (uint8_t)random64(&seed);
    for (unsigned offset = 0; offset < 64; ++offset)
        for (unsigned b = 0; b < sizeof blocks / sizeof *blocks; ++b)
            for (unsigned j = 0; j < sizeof tails / sizeof *tails; ++j)
                message(input + offset, 64 * blocks[b] + tails[j]);
    /* Replay the known-answer messages, including the million-byte case,
       through the native adapter as well as the standalone C check. */
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        memset(input + i, 'a', cases[i].n);
        message(input + i, (uint32_t)cases[i].n);
    }
    /* The bit length carries into a third byte at 8192 bytes. Check
       every tail on both sides with binary, padding-like final bytes. */
    for (uint32_t n = 8192 - 64; n < 8192 + 64; ++n) {
        uint8_t *msg = input + n % 64;
        memset(msg, 0xff, n);
        memset(msg + n - 64, 0, 64);
        msg[n - 1 - n % 64] = 0x80;
        message(msg, n);
    }
    /* Vary the starting address independently from the final partial
       block. Keep binary messages distinct even at the same length. */
    for (unsigned offset = 0; offset < 64; ++offset) {
        uint8_t *msg = input + offset;
        for (unsigned tail = 0; tail < 64; ++tail) {
            unsigned n = 64 + tail;
            for (unsigned j = 0; j < n; ++j) msg[j] = (uint8_t)(j * 37 + offset);
            msg[n - 2] = 0x80;
            msg[n - 1] = 0;
            message(msg, n);
        }
    }
    /* Exercise every possible final byte just before the padding and
       length field, including short messages and complete blocks. */
    const unsigned lengths[] = {1, 55, 56, 63, 64, 65};
    for (unsigned i = 0; i < sizeof lengths / sizeof *lengths; ++i) {
        unsigned n = lengths[i];
        for (unsigned last = 0; last < 256; ++last) {
            uint8_t *msg = input + last % 64;
            for (unsigned j = 0; j < n - 1; ++j) msg[j] = (uint8_t)j;
            msg[n - 1] = (uint8_t)last;
            message(msg, n);
        }
    }
    /* Pass the short and two-block known-answer inputs through both
       adapters at every alignment, not just the standalone C checks. */
    for (unsigned offset = 0; offset < 64; ++offset) {
        memcpy(input + offset, "abc", 3);
        message(input + offset, 3);
        memcpy(input + offset, two_blocks, sizeof two_blocks - 1);
        message(input + offset, sizeof two_blocks - 1);
    }
    /* Check a 16-bit byte counter rollover independently of the starting
       address, including both sides of the last partial-block cutoff. */
    const unsigned long_lengths[] = {65527, 65528, 65529, 65535, 65536, 65537};
    for (unsigned i = 0; i < 65537 + 63; ++i) input[i] = (uint8_t)random64(&seed);
    for (unsigned i = 0; i < sizeof starts / sizeof *starts; ++i)
        for (unsigned j = 0; j < sizeof long_lengths / sizeof *long_lengths; ++j)
            message(input + starts[i], long_lengths[j]);
    /* Cover every start and end alignment for three full blocks and
       a tail. Keep block boundaries visible even for all-zero tails. */
    for (unsigned offset = 0; offset < 64; ++offset) {
        uint8_t *msg = input + offset;
        memset(msg, 0, 255);
        for (unsigned b = 0; b < 3; ++b) {
            msg[64 * b] = (uint8_t)(offset + b + 1);
            msg[64 * b + 63] = (uint8_t)(255 - b);
        }
        for (unsigned tail = 0; tail < 64; ++tail) message(msg, 192 + tail);
    }
    /* Deliver identical ASCII messages at all offsets. Exercise both
       sides of the padding and block boundaries after four full blocks. */
    const unsigned lengths4[] = {311, 312, 313, 319, 320, 321};
    for (unsigned offset = 0; offset < 64; ++offset) {
        for (unsigned i = 0; i < 321; ++i) input[offset + i] = 'a' + i % 26;
        for (unsigned j = 0; j < sizeof lengths4 / sizeof *lengths4; ++j)
            message(input + offset, lengths4[j]);
    }
    /* The native adapter starts at byte 64 plus the offset. End the
       message at a page boundary or an eight-byte distance from it,
       then step one byte in either direction at every alignment. */
    for (unsigned offset = 0; offset < 64; ++offset) {
        uint8_t *msg = input + offset;
        unsigned end = 4096 - 64 - offset;
        for (unsigned j = 0; j <= end; ++j) msg[j] = (uint8_t)(j + j / 64);
        for (unsigned j = 0; j < 3; ++j) {
            message(msg, end - 9 + j);
            message(msg, end - 1 + j);
        }
    }
    /* Exercise every final byte position in the second block, with
       independently varying input alignment. The last byte alternates
       between binary zero and 0x80, both ordinary message data. */
    for (unsigned offset = 0; offset < 64; ++offset) {
        uint8_t *msg = input + offset;
        for (unsigned i = 0; i < 128; ++i) msg[i] = (uint8_t)(offset + 23 * i);
        for (unsigned n = 65; n <= 128; ++n) {
            uint8_t last = msg[n - 1];
            msg[n - 1] = (n & 1) ? 0 : 128;
            message(msg, n);
            msg[n - 1] = last;
        }
    }
    /* Check every tail length after five full blocks at every offset.
       Use a different repeated byte for each successive block. */
    for (unsigned offset = 0; offset < 64; ++offset) {
        uint8_t *msg = input + offset;
        for (unsigned i = 0; i < 383; ++i) msg[i] = (uint8_t)(offset + i / 64);
        for (unsigned tail = 0; tail < 64; ++tail) message(msg, 320 + tail);
    }
    /* Check a CRLF text stream with all 64 starting positions in
       a line and every possible length of its final partial line. */
    const char line[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz\r\n";
    _Static_assert(sizeof line == 65, "line length");
    for (unsigned i = 0; i < 9 * 64; ++i) input[i] = line[i % 64];
    for (unsigned offset = 0; offset < 64; ++offset)
        for (unsigned n = 448; n < 512; ++n) message(input + offset, n);
    /* Pass a buffer of NUL-separated characters at every alignment.
       Include odd lengths so the last character can lack a terminator. */
    for (unsigned i = 0; i < 10 * 64; ++i) input[i] = i % 2 ? 0 : ' ' + (i / 2) % 95;
    for (unsigned offset = 0; offset < 64; ++offset)
        for (unsigned n = 512; n < 576; ++n) message(input + offset, n);
    /* Treat UTF-8 as bytes. Start and stop both inside and between
       three-byte characters, without replacing partial sequences. */
    for (unsigned i = 0; i < 240; ++i) {
        input[3 * i] = 0xe4;
        input[3 * i + 1] = 0xb8;
        input[3 * i + 2] = 0x80 + i % 64;
    }
    for (unsigned offset = 0; offset < 64; ++offset)
        for (unsigned n = 576; n < 640; ++n) message(input + offset, n);
    /* Hash a stream of little-endian sample numbers. Cover all byte
       alignments, including starts and ends inside a sample. */
    for (unsigned i = 0; i < 192; ++i) {
        uint32_t sample = UINT32_C(0x1234ff80) + i;
        for (unsigned j = 0; j < 4; ++j) input[4 * i + j] = (uint8_t)(sample >> (8 * j));
    }
    for (unsigned offset = 0; offset < 64; ++offset)
        for (unsigned n = 640; n < 704; ++n) message(input + offset, n);
    /* Each record is a big-endian sequence number followed by its
       bytewise complement. Both fragment edges cross record boundaries. */
    for (unsigned i = 0; i < 104; ++i) {
        uint32_t seq = UINT32_C(0x00ffffd0) + i;
        for (unsigned j = 0; j < 4; ++j) {
            uint8_t byte = (uint8_t)(seq >> (24 - 8 * j));
            input[8 * i + j] = byte;
            input[8 * i + 4 + j] = (uint8_t)~byte;
        }
    }
    for (unsigned offset = 0; offset < 64; ++offset)
        for (unsigned n = 704; n < 768; ++n) message(input + offset, n);
    /* Fragment seven-byte ASCII records at every starting offset
       and every final block length, including partial numeric fields. */
    for (unsigned i = 0; i < 128; ++i) {
        uint8_t *p = input + i * 7;
        memcpy(p, "id:000;", 7);
        p[3] += i / 100;
        p[4] += i / 10 % 10;
        p[5] += i % 10;
    }
    for (unsigned offset = 0; offset < 64; ++offset)
        for (unsigned n = 768; n < 832; ++n) message(input + offset, n);
    /* Pack three-byte record numbers with their big-endian copies.
       Unaligned starts split both the records and their byte order;
       the final partial record can land at any padding boundary. */
    for (unsigned i = 0; i < 160; ++i) {
        uint32_t value = 0xffff - 80 + i;
        for (unsigned j = 0; j < 3; ++j) {
            input[6 * i + j] = (uint8_t)(value >> (8 * j));
            input[6 * i + 5 - j] = input[6 * i + j];
        }
    }
    for (unsigned offset = 0; offset < 64; ++offset)
        for (unsigned n = 832; n < 896; ++n) message(input + offset, n);
    /* Include literal padding-like bytes inside the message. Walk
       the marker and a trailing nonzero byte across word and block
       boundaries, ending on every possible partial-block length. */
    memset(input, 0, 1024);
    for (unsigned i = 0; i < 16; ++i) {
        input[64 * i + i] = 0x80;
        input[64 * i + 63 - i] = (uint8_t)(i + 1);
    }
    for (unsigned offset = 0; offset < 64; ++offset)
        for (unsigned n = 896; n < 960; ++n) message(input + offset, n);
    /* Each 17-byte record carries a one-byte tag and two 64-bit
       counters in opposite byte orders. Neither the record nor the
       counters stay aligned with the hash block across the stream. */
    for (unsigned i = 0; i < 64; ++i) {
        uint8_t *record = input + 17 * i;
        record[0] = (uint8_t)(128 + i);
        uint64_t rising = (UINT64_C(1) << 32) - 32 + i;
        uint64_t falling = (UINT64_C(1) << 63) + 31 - i;
        for (unsigned j = 0; j < 8; ++j) {
            record[1 + j] = (uint8_t)(rising >> (8 * j));
            record[16 - j] = (uint8_t)(falling >> (8 * j));
        }
    }
    for (unsigned offset = 0; offset < 64; ++offset)
        for (unsigned n = 960; n < 1024; ++n) message(input + offset, n);
    /* A tab and a newline separate fixed-width text fields. Include
       every offset and final block length across a 1 KiB message. */
    for (unsigned i = 0; i < 128; ++i) {
        uint8_t *record = input + 9 * i;
        memcpy(record, "000\tdata\n", 9);
        record[0] += i / 100;
        record[1] += i / 10 % 10;
        record[2] += i % 10;
    }
    for (unsigned offset = 0; offset < 64; ++offset)
        for (unsigned n = 1024; n < 1088; ++n) message(input + offset, n);
    /* Interleave little- and big-endian copies of each counter so
       a block can start at any byte of either representation. */
    for (unsigned i = 0; i < 304; ++i) {
        input[4 * i] = input[4 * i + 3] = (uint8_t)i;
        input[4 * i + 1] = input[4 * i + 2] = (uint8_t)(i >> 8);
    }
    for (unsigned offset = 0; offset < 64; ++offset)
        for (unsigned n = 1088; n < 1152; ++n) message(input + offset, n);
    /* Three-byte records split at different positions in consecutive
       blocks. Test every offset and padding length, including a final
       partial record. */
    for (unsigned i = 0; i < 426; ++i) {
        input[3 * i] = (uint8_t)(i >> 8);
        input[3 * i + 1] = (uint8_t)i;
        input[3 * i + 2] = (uint8_t)~i;
    }
    for (unsigned offset = 0; offset < 64; ++offset)
        for (unsigned n = 1152; n < 1216; ++n) message(input + offset, n);
    /* NUL-terminated four-byte characters. Vary both ends of the
       message through every byte of a character and block. */
    for (unsigned i = 0; i < 269; ++i) {
        input[5 * i] = 0xf0;
        input[5 * i + 1] = 0x9f;
        input[5 * i + 2] = 0x80 | (i >> 6);
        input[5 * i + 3] = 0x80 | (i & 63);
        input[5 * i + 4] = 0;
    }
    for (unsigned offset = 0; offset < 64; ++offset)
        for (unsigned n = 1216; n < 1280; ++n) message(input + offset, n);
    /* Store the same counter in both byte orders. Start inside either
       copy and sweep two complete blocks of end offsets. */
    for (unsigned i = 0; i < 184; ++i) {
        uint32_t value = UINT32_C(0x7fffffa0) + i;
        for (unsigned j = 0; j < 4; ++j) {
            input[8 * i + j] = value >> (8 * j);
            input[8 * i + 7 - j] = value >> (8 * j);
        }
    }
    for (unsigned offset = 0; offset < 64; ++offset)
        for (unsigned n = 1280; n < 1408; ++n) message(input + offset, n);
    /* Alternate a single set bit with its complement in each byte
       pair. Move the bit through all eight positions while the last
       block crosses both padding boundaries at every alignment. */
    for (unsigned i = 0; i < 800; ++i) {
        uint8_t bit = 1u << ((i + i / 8) % 8);
        input[2 * i] = bit;
        input[2 * i + 1] = (uint8_t)~bit;
    }
    for (unsigned offset = 0; offset < 64; ++offset)
        for (unsigned n = 1408; n < 1536; ++n) message(input + offset, n);
    /* Hash a sequence of length-prefixed records containing binary
       data. Start at every byte alignment and end at every position
       in two successive blocks, including inside the length fields. */
    for (unsigned i = 0; i < 54; ++i) {
        input[32 * i] = 0;
        input[32 * i + 1] = 30;
        for (unsigned j = 0; j < 30; ++j)
            input[32 * i + 2 + j] = (uint8_t)(17 * i + 13 * j);
    }
    for (unsigned offset = 0; offset < 64; ++offset)
        for (unsigned n = 1536; n < 1664; ++n) message(input + offset, n);
    /* Three-byte samples cross successive block boundaries in different
       positions. Sweep both partial and complete samples at either end. */
    for (unsigned i = 0; i < 619; ++i) {
        input[3 * i] = (uint8_t)(i >> 8);
        input[3 * i + 1] = (uint8_t)i;
        input[3 * i + 2] = (uint8_t)(255 - i);
    }
    for (unsigned offset = 0; offset < 64; ++offset)
        for (unsigned n = 1664; n < 1792; ++n) message(input + offset, n);
    /* Each line has an ASCII letter, a two-byte UTF-8 character and
       CRLF. The five-byte stride splits the character and the line
       ending across different blocks as the starting offset changes. */
    for (unsigned i = 0; i < 400; ++i) {
        input[5 * i] = (uint8_t)('A' + i % 26);
        input[5 * i + 1] = (uint8_t)(0xc2 + i / 64);
        input[5 * i + 2] = (uint8_t)(0x80 + i % 64);
        input[5 * i + 3] = 13;
        input[5 * i + 4] = 10;
    }
    for (unsigned offset = 0; offset < 64; ++offset)
        for (unsigned n = 1792; n < 1920; ++n) message(input + offset, n);
    /* Seven-byte records with a little-endian counter and both
       padding-like bytes. The counter straddles block boundaries. */
    for (unsigned i = 0; i < 302; ++i) {
        input[7 * i] = 0x80;
        input[7 * i + 1] = 0;
        for (unsigned j = 0; j < 4; ++j) input[7 * i + 2 + j] = (uint8_t)(i >> (8 * j));
        input[7 * i + 6] = 255;
    }
    for (unsigned offset = 0; offset < 64; ++offset)
        for (unsigned n = 1920; n < 2048; ++n) message(input + offset, n);
    /* Start and end inside fixed-width lines, spanning every final
       block length on messages of at least 2048 bytes. */
    for (unsigned i = 0; i < 224; ++i)
        check(snprintf((char *)input + 10 * i, 11, "row %05u\n", i) == 10, "line length");
    for (unsigned offset = 0; offset < 64; ++offset)
        for (unsigned n = 2048; n < 2176; ++n) message(input + offset, n);
    /* Six-byte records with a four-byte UTF-8 scalar between ASCII
       brackets. Both ends can split a scalar or abut a bracket. */
    for (unsigned i = 0; i < 395; ++i) {
        input[6 * i] = '[';
        input[6 * i + 1] = 0xf0;
        input[6 * i + 2] = 0x90;
        input[6 * i + 3] = (uint8_t)(0x80 + i / 64);
        input[6 * i + 4] = (uint8_t)(0x80 + i % 64);
        input[6 * i + 5] = ']';
    }
    for (unsigned offset = 0; offset < 64; ++offset)
        for (unsigned n = 2176; n < 2304; ++n) message(input + offset, n);
    /* Slice fixed-width decimal records at every alignment, including
       windows that start or end between CR and LF. */
    for (unsigned i = 0; i < 312; ++i)
        check(snprintf((char *)input + 8 * i, 9, "k=%04u\r\n", i) == 8, "record size");
    for (unsigned offset = 0; offset < 64; ++offset)
        for (unsigned n = 2304; n < 2432; ++n) message(input + offset, n);
    /* Slice length-prefixed binary fields across the padding boundary.
       Embedded NUL and 0x80 bytes are part of the message. */
    for (unsigned i = 0; i < 656; ++i) {
        input[4 * i] = 3;
        input[4 * i + 1] = (uint8_t)i;
        input[4 * i + 2] = (uint8_t)(i >> 8);
        input[4 * i + 3] = 0x80;
    }
    for (unsigned offset = 0; offset < 64; ++offset)
        for (unsigned n = 2432; n < 2560; ++n) message(input + offset, n);
    /* Start and end at every byte in a stream of big-endian counters
       interspersed with zero bytes and non-ASCII payload markers. */
    for (unsigned i = 0; i < 688; ++i) {
        input[4 * i] = (uint8_t)(i >> 8);
        input[4 * i + 1] = (uint8_t)i;
        input[4 * i + 2] = 0;
        input[4 * i + 3] = (uint8_t)(128 + i % 128);
    }
    for (unsigned offset = 0; offset < 64; ++offset)
        for (unsigned n = 2560; n < 2688; ++n) message(input + offset, n);
    /* Slice little-endian counters with alternating text and binary
       tags at each byte alignment and two full blocks of end positions. */
    for (unsigned i = 0; i < 720; ++i) {
        input[4 * i] = (uint8_t)i;
        input[4 * i + 1] = (uint8_t)(i >> 8);
        input[4 * i + 2] = i % 2 ? ':' : 0xff;
        input[4 * i + 3] = i % 2 ? '\n' : 0;
    }
    for (unsigned offset = 0; offset < 64; ++offset)
        for (unsigned n = 2688; n < 2816; ++n) message(input + offset, n);
    finish_cases();
}
