#include "../byte_scan.c"
#include "cases.h"
#include <ctype.h>

enum { block = 2 * 256 * 256 };

static void verify(size_t start, size_t n) {
    for (size_t pos = start; pos < start + n; ++pos) {
        int i = source[pos];
        int want = isspace(i) ? 1 : i && strchr("()[]{}", i) ? 2 :
                   i && strchr(",:;", i) ? 4 : i == '"' ? 8 : 0;
        check(flags[pos] == want, "byte class");
    }
    feed(source + start, n);
    complete(flags + start, n);
}

int main(int argc, char **argv) {
    begin_cases(argc, argv);
    uint64_t seed = 11;
    for (int i = 0; i < 256; ++i) source[i] = i;
    for (int i = 256; i < block; ++i) source[i] = (unsigned char)random64(&seed);
    /* Every adjacent byte pair, with the last pair flush against the end. */
    for (int i = 0; i < 65536; ++i) {
        source[size - block + 2 * i] = i >> 8;
        source[size - block + 2 * i + 1] = i & 255;
    }
    memset(flags, 0xff, sizeof flags);
    run();
    verify(0, block);
    verify(size - block, block);
    for (size_t i = block; i < size - block; ++i) check(!flags[i], "NUL class");

    /* Disjoint 256-byte slots place each window at every cache-line
       offset. Include its two neighbors in the byte comparison. */
    static const unsigned lengths[] = {0, 1, 7, 8, 9, 15, 16, 17, 31, 32, 33,
                                       63, 64, 65, 127, 128, 129};
    const char hits[] = " \t\r\n\v\f()[]{}:;,\"";
    const char misses[] = "0123!#Aaz@/.$?<>";
    enum { widths = sizeof lengths / sizeof *lengths, windows = 4 * widths * 64 };
    for (unsigned w = 0; w < windows; ++w) {
        unsigned mode = w / (widths * 64), n = lengths[w / 64 % widths];
        size_t start = block + w * 256 + w % 64;
        source[start] = '(';
        source[start + n + 1] = '"';
        for (unsigned j = 0; j < n; ++j) {
            int hit = mode == 0 || (mode == 2 && j + 1 == n) || (mode == 3 && !(j % 2));
            source[start + j + 1] = hit ? hits[j % (sizeof hits - 1)] :
                                          misses[j % (sizeof misses - 1)];
        }
    }
    /* One distinguished byte in the center of a 65-byte window, at
       each offset modulo 64. Mix arbitrary neighbors with delimiters so
       the two surrounding classifications need not match. */
    enum { base = block + windows * 256, probes = 256 * 64 };
    _Static_assert(base + probes * 256 <= size - block, "scan windows overlap");
    for (unsigned w = 0; w < probes; ++w) {
        unsigned char *p = source + base + w * 256 + w % 64;
        for (unsigned j = 0; j < 67; ++j) p[j] = (unsigned char)random64(&seed);
        p[32] = hits[w % (sizeof hits - 1)];
        p[33] = (unsigned char)(w / 64);
        p[34] = misses[w % (sizeof misses - 1)];
    }
    /* Place each ordered byte pair across a 64-byte boundary rather
       than on its even side. Keep distinct guards on both sides. */
    enum { pairs = 256 * 256, seam = base + probes * 256,
           pages = seam + pairs * 128, spans = 3 * 64 };
    _Static_assert(pages % 4096 == 0 && pages + 4095 + spans * 12288 <= size - block,
                   "page windows overlap");
    size_t align = (4096 - (uintptr_t)source % 4096) % 4096;
    for (unsigned w = 0; w < pairs; ++w) {
        unsigned char *p = source + align + seam + w * 128 + 62;
        p[0] = ' ';
        p[1] = w >> 8;
        p[2] = w & 255;
        p[3] = ';';
    }
    for (unsigned w = 0; w < spans; ++w) {
        unsigned char *p = source + align + pages + w * 12288 + 4095 - w % 64;
        unsigned n = 4095 + w / 64;
        for (unsigned j = 0; j < n + 2; ++j) p[j] = (unsigned char)(j * 127 + w);
        p[0] = p[n + 1] = '"';
    }
    /* Repeat each ASCII byte beside its high-bit twin in alternating
       lanes. The high-bit copy must never inherit delimiter flags. */
    enum { twins = pages + spans * 12288, runs = 128 * 8 };
    _Static_assert(twins + 4095 + runs * 128 <= size - block, "twin windows overlap");
    for (unsigned w = 0; w < runs; ++w) {
        unsigned char *p = source + align + twins + w * 128 + w % 8;
        p[0] = '(';
        for (unsigned j = 1; j <= 64; ++j) p[j] = (w / 8) | ((j % 2) << 7);
        p[65] = ')';
    }
    /* Every ordered ASCII pair followed by its high-bit mirror, with
       both guards included. The first byte slides through a cache line. */
    enum { quartets = twins + runs * 128, quartet_count = 128 * 128 };
    _Static_assert(quartets + 4095 + quartet_count * 128 <= size - block, "quartet windows");
    for (unsigned w = 0; w < quartet_count; ++w) {
        unsigned char *p = source + align + quartets + w * 128 + w % 64;
        p[0] = '\n';
        p[1] = w / 128;
        p[2] = w % 128;
        p[3] = p[2] | 128;
        p[4] = p[1] | 128;
        p[5] = ']';
    }
    /* Sweep a classified byte, an arbitrary neighbor and their high-bit
       toggles across every word boundary. Include both outside guards. */
    enum { ribbons = quartets + quartet_count * 128, ribbon_count = 16 * 256 * 8 };
    _Static_assert(sizeof hits == 17 && ribbons + 4095 + ribbon_count * 64 <= size - block,
                   "ribbon windows");
    for (unsigned w = 0; w < ribbon_count; ++w) {
        unsigned char *p = source + align + ribbons + w * 64 + w % 8;
        memset(p, 'a', 18);
        p[0] = ':';
        p[7] = hits[w / 2048];
        p[8] = (w / 8) % 256;
        p[9] = p[7] ^ 128;
        p[10] = p[8] ^ 128;
        p[17] = ' ';
    }
    /* Place every three-delimiter sequence at each byte phase, then
       mirror it with the high bits set. Neither guard is a delimiter. */
    enum { groups = ribbons + ribbon_count * 64, triples = 16 * 16 * 16 * 8 };
    _Static_assert(groups + 4095 + triples * 16 <= size - block, "delimiter windows");
    for (unsigned w = 0; w < triples; ++w) {
        unsigned char *p = source + align + groups + w * 16 + w % 8;
        p[0] = 0;
        p[7] = 255;
        for (unsigned j = 0; j < 3; ++j) {
            p[j + 1] = hits[(w >> (3 + 4 * j)) & 15];
            p[6 - j] = p[j + 1] | 128;
        }
    }
    /* Cross every pair with a separator between the two bytes. Repeat
       around a different separator with both high bits toggled. */
    enum { spaced = groups + triples * 16 };
    _Static_assert(spaced + 4095 + pairs * 16 <= size - block, "spaced pairs");
    for (unsigned w = 0; w < pairs; ++w) {
        unsigned char *p = source + align + spaced + w * 16 + w % 8;
        p[0] = '[';
        p[1] = w >> 8;
        p[2] = '\r';
        p[3] = w & 255;
        p[4] = p[1] ^ 128;
        p[5] = '"';
        p[6] = p[3] ^ 128;
        p[7] = ']';
    }
    /* Pair all four-delimiter runs with their high-bit twins in the
       opposite order. Center the transition on a 16-byte boundary. */
    enum { runs4 = spaced + pairs * 16, quads = 16 * 16 * 16 * 16 };
    _Static_assert(runs4 + 4095 + quads * 32 <= size - block, "four-delimiter runs");
    for (unsigned w = 0; w < quads; ++w) {
        unsigned char *p = source + align + runs4 + w * 32 + 11;
        p[0] = 255;
        p[9] = 0;
        for (unsigned j = 0; j < 4; ++j) {
            p[j + 1] = hits[(w >> (4 * j)) & 15];
            p[8 - j] = p[j + 1] | 128;
        }
    }
    /* Place arbitrary bytes one word apart at the same lane offset.
       Reverse the surrounding hit and miss pattern in the second word. */
    enum { borders = runs4 + quads * 32 };
    _Static_assert(borders + 4095 + pairs * 32 <= size - block, "word borders");
    for (unsigned w = 0; w < pairs; ++w) {
        unsigned char *p = source + align + borders + w * 32 + w % 8;
        p[0] = 0;
        p[17] = 255;
        for (unsigned j = 1; j < 8; ++j) {
            unsigned index = (w + j) % 16;
            p[j] = j % 2 ? hits[index] : misses[index];
            p[j + 8] = j % 2 ? misses[index] : hits[index];
        }
        p[8] = w >> 8;
        p[16] = w & 255;
    }
    /* Bracket each byte with every ordered pair of delimiters. Place
       the last delimiter before the reversed copy on a word boundary. */
    enum { flank = borders + pairs * 32, brackets = 16 * 256 * 16 };
    _Static_assert(flank + 4095 + brackets * 32 <= size - block, "delimiter pairs");
    for (unsigned w = 0; w < brackets; ++w) {
        unsigned char *p = source + align + flank + w * 32 + 13;
        p[0] = 0;
        p[1] = hits[w >> 12];
        p[2] = (w >> 4) & 255;
        p[3] = hits[w & 15];
        p[4] = p[3] | 128;
        p[5] = p[2] ^ 128;
        p[6] = p[1] | 128;
        p[7] = 255;
    }
    /* Cross every byte pair at a word boundary. Compare the same pair
       with both high bits flipped, then reverse it at the next boundary. */
    enum { reflected = flank + brackets * 32 };
    _Static_assert(reflected + 4095 + pairs * 32 <= size - block, "reflected pairs");
    for (unsigned w = 0; w < pairs; ++w) {
        unsigned char *p = source + align + reflected + w * 32 + 6;
        p[0] = 128;
        p[1] = w >> 8;
        p[2] = w & 255;
        p[3] = hits[w & 15];
        p[4] = p[1] ^ 128;
        p[5] = p[2] ^ 128;
        p[6] = hits[w >> 12];
        p[7] = 0;
        p[8] = 255;
        p[9] = p[2];
        p[10] = p[1];
        p[11] = 127;
    }
    /* Exhaust hit masks across two full words. At each position
       the miss differs from the corresponding hit only in bit seven. */
    enum { stripes = reflected + pairs * 32 };
    _Static_assert(stripes + 4095 + pairs * 32 <= size - block, "hit masks");
    for (unsigned w = 0; w < pairs; ++w) {
        unsigned char *p = source + align + stripes + w * 32 + 7;
        p[0] = '@';
        for (unsigned j = 0; j < 16; ++j)
            p[j + 1] = (w >> j) & 1 ? hits[j] : hits[j] | 128;
        p[17] = 254;
    }
    /* Split every eight-lane sequence of the four nonzero classes
       over a 16-byte boundary. Repeat it with the high bits set so
       the next eight lanes must all have class zero. */
    const char classes[] = " (:\"";
    enum { tags = stripes + pairs * 32, patterns = 1 << 16 };
    _Static_assert(tags + 4095 + patterns * 32 <= size - block, "class patterns");
    for (unsigned w = 0; w < patterns; ++w) {
        unsigned char *p = source + align + tags + w * 32 + 11;
        p[0] = 253;
        p[17] = 252;
        for (unsigned j = 0; j < 8; ++j) {
            p[j + 1] = classes[(w >> (2 * j)) & 3];
            p[j + 9] = p[j + 1] | 128;
        }
    }
    /* Exhaust the hit masks of the last 16 lanes of a 17-byte scan.
       The first and last bytes have opposite hit status so a partial
       final vector cannot reuse the corresponding first lane. */
    enum { tails = tags + patterns * 32 };
    _Static_assert(tails + 4095 + patterns * 32 <= size - block, "tail masks");
    for (unsigned w = 0; w < patterns; ++w) {
        unsigned char *p = source + align + tails + w * 32 + 13;
        p[0] = '(';
        p[1] = w & 0x8000 ? 0 : ' ';
        for (unsigned j = 0; j < 16; ++j)
            p[j + 2] = (w >> j) & 1 ? hits[j] : misses[j];
        p[18] = ')';
    }
    /* Alternate all four classes with their unclassified high-bit
       twins. Stop one byte short of two words, replacing the final
       miss with a classified guard outside the scan. */
    const char delimiters[] = "\f];\"";
    enum { gaps = tails + patterns * 32 };
    _Static_assert(gaps + 4095 + patterns * 32 <= size - block, "separated classes");
    for (unsigned w = 0; w < patterns; ++w) {
        unsigned char *p = source + align + gaps + w * 32 + 7;
        p[0] = ']';
        for (unsigned j = 0; j < 8; ++j) {
            unsigned char hit = delimiters[(w >> (2 * j)) & 3];
            p[2 * j + 1] = hit;
            p[2 * j + 2] = j == 7 ? ':' : hit | 128;
        }
    }
    /* Exhaust two independent eight-lane hit masks, separated by
       seven unclassified high bytes. At every alignment the second
       mask starts one lane earlier in its word than the first. */
    enum { split = gaps + patterns * 32 };
    _Static_assert(split + 4095 + patterns * 32 <= size - block, "split masks");
    for (unsigned w = 0; w < patterns; ++w) {
        unsigned char *p = source + align + split + w * 32 + w % 8;
        p[0] = '{';
        for (unsigned j = 0; j < 8; ++j) {
            p[j + 1] = (w >> j) & 1 ? hits[j] : 0;
            p[j + 16] = (w >> (j + 8)) & 1 ? hits[j + 8] : 0;
        }
        for (unsigned j = 0; j < 7; ++j) p[j + 9] = hits[j] | 128;
        p[24] = '}';
    }
    /* A three-byte miss between masks shifts the second set of hits
       across a word boundary. Complement high bits rather than using
       NULs for the masked lanes. The two appearances of each ASCII
       character must produce different flags when only one bit is set. */
    enum { stagger = split + patterns * 32 };
    _Static_assert(stagger + 4095 + patterns * 32 <= size - block, "staggered masks");
    for (unsigned w = 0; w < patterns; ++w) {
        unsigned char *p = source + align + stagger + w * 32 + w % 8;
        p[0] = '[';
        for (unsigned j = 0; j < 8; ++j) {
            unsigned c = hits[(j + w) % 16];
            p[1 + j] = (w >> j) & 1 ? c : c | 128;
            p[12 + j] = (w >> (8 + j)) & 1 ? c : c | 128;
        }
        p[9] = 0;
        p[10] = 255;
        p[11] = 'A';
        p[20] = ']';
    }
    /* Each four-lane mask is followed by a different delimiter.
       The five-byte stride puts each delimiter at a different phase
       relative to both the mask and the machine word. */
    enum { chunks = stagger + patterns * 32 };
    _Static_assert(chunks + 4095 + patterns * 32 <= size - block, "chunk masks");
    for (unsigned w = 0; w < patterns; ++w) {
        unsigned char *p = source + align + chunks + w * 32 + w % 8;
        p[0] = '{';
        for (unsigned j = 0; j < 16; ++j) {
            p[1 + j + j / 4] = (w >> j) & 1 ? hits[j] : misses[j];
            if (j % 4 == 3) p[2 + j + j / 4] = hits[j];
        }
        p[21] = '}';
    }
    /* Every adjacent pair holds one delimiter and its high-bit twin.
       Reverse pairs independently and slide the 32-byte payload so
       vector boundaries can fall either within or between pairs. */
    enum { paired = chunks + patterns * 32 };
    _Static_assert(paired + 4095 + patterns * 64 <= size - block, "paired masks");
    for (unsigned w = 0; w < patterns; ++w) {
        unsigned char *p = source + align + paired + w * 64 + w % 16;
        p[0] = ',';
        for (unsigned j = 0; j < 16; ++j) {
            unsigned swap = (w >> j) & 1;
            p[1 + 2 * j + swap] = hits[j];
            p[2 + 2 * j - swap] = hits[j] | 128;
        }
        p[33] = ';';
    }
    /* Flip bit 5 in any subset of the delimiter alphabet. A tab
       becomes a close paren and a form feed becomes a comma, changing
       class rather than turning into a miss. Mirror the lanes with
       bit 7 set to distinguish such changes from high-bit aliases. */
    enum { toggles = paired + patterns * 64 };
    _Static_assert(toggles + 4095 + patterns * 64 <= size - block, "class toggles");
    for (unsigned w = 0; w < patterns; ++w) {
        unsigned char *p = source + align + toggles + w * 64 + w % 16;
        p[0] = ':';
        for (unsigned j = 0; j < 16; ++j) {
            p[1 + j] = hits[j] ^ (((w >> j) & 1) << 5);
            p[32 - j] = p[1 + j] | 128;
        }
        p[33] = ' ';
    }
    /* Put each possible high-bit mask on the odd lanes. The even
       lanes classify as quotes only where neighboring masks differ.
       A 31-byte interior forces the final lane into the tail. */
    enum { odd = toggles + patterns * 64 };
    _Static_assert(odd + 4095 + patterns * 64 <= size - block, "odd lane masks");
    for (unsigned w = 0; w < patterns; ++w) {
        unsigned char *p = source + align + odd + w * 64 + w % 16;
        p[0] = '[';
        for (unsigned j = 0; j < 16; ++j) {
            p[2 * j + 1] = hits[j] | (((w >> j) & 1) << 7);
            if (j) p[2 * j] = ((w ^ (w >> 1)) >> (j - 1)) & 1 ? '"' : 0;
        }
        p[32] = ']';
    }
    /* Separate two complementary 16-byte masks with a NUL. Each
       delimiter appears once and its high-bit copy crosses the NUL
       in the other half, one lane out of phase. */
    enum { halves = odd + patterns * 64 };
    _Static_assert(halves + 4095 + patterns * 64 <= size - block, "split masks");
    for (unsigned w = 0; w < patterns; ++w) {
        unsigned char *p = source + align + halves + w * 64 + w % 16;
        p[0] = '(';
        p[17] = 0;
        p[34] = ')';
        for (unsigned j = 0; j < 16; ++j) {
            p[1 + j] = hits[j] | (((w >> j) & 1) << 7);
            p[18 + j] = p[1 + j] ^ 128;
        }
    }
    /* Follow each mask with its transitions, separated by a quote
       and its high-bit twin. The second half hits exactly where the
       adjacent mask bits differ, including the wraparound edge. */
    enum { edges = halves + patterns * 64 };
    _Static_assert(edges + 4095 + patterns * 64 <= size - block, "edge masks");
    for (unsigned w = 0; w < patterns; ++w) {
        unsigned char *p = source + align + edges + w * 64 + w % 16;
        p[0] = 0;
        p[17] = '"';
        p[18] = '"' | 128;
        p[35] = '\n';
        for (unsigned j = 0; j < 16; ++j) {
            unsigned bit = (w >> j) & 1, next = (w >> ((j + 1) % 16)) & 1;
            p[1 + j] = bit ? hits[j] : misses[j];
            p[19 + j] = bit != next ? hits[j] : hits[j] | 128;
        }
    }
    memset(flags, 0xff, sizeof flags);
    run();
    for (unsigned w = 0; w < windows; ++w) {
        uint32_t range[] = {w % 64, lengths[w / 64 % widths]};
        feed(range, sizeof range);
        verify(block + w * 256 + range[0], range[1] + 2);
    }
    for (unsigned w = 0; w < probes; ++w) {
        uint32_t range[] = {w % 64, 65};
        feed(range, sizeof range);
        verify(base + w * 256 + range[0], range[1] + 2);
    }
    for (unsigned w = 0; w < pairs; ++w) {
        uint32_t range[] = {62, 2};
        feed(range, sizeof range);
        verify(align + seam + w * 128 + 62, 4);
    }
    for (unsigned w = 0; w < spans; ++w) {
        uint32_t range[] = {4095 - w % 64, 4095 + w / 64};
        feed(range, sizeof range);
        verify(align + pages + w * 12288 + range[0], range[1] + 2);
    }
    for (unsigned w = 0; w < runs; ++w) {
        uint32_t range[] = {w % 8, 64};
        feed(range, sizeof range);
        verify(align + twins + w * 128 + range[0], range[1] + 2);
    }
    for (unsigned w = 0; w < quartet_count; ++w) {
        uint32_t range[] = {w % 64, 4};
        feed(range, sizeof range);
        verify(align + quartets + w * 128 + range[0], 6);
    }
    for (unsigned w = 0; w < ribbon_count; ++w) {
        uint32_t range[] = {w % 8, 16};
        feed(range, sizeof range);
        verify(align + ribbons + w * 64 + range[0], 18);
    }
    for (unsigned w = 0; w < triples; ++w) {
        uint32_t range[] = {w % 8, 6};
        feed(range, sizeof range);
        verify(align + groups + w * 16 + range[0], 8);
    }
    for (unsigned w = 0; w < pairs; ++w) {
        uint32_t range[] = {w % 8, 6};
        feed(range, sizeof range);
        verify(align + spaced + w * 16 + range[0], 8);
    }
    for (unsigned w = 0; w < quads; ++w) {
        uint32_t range[] = {11, 8};
        feed(range, sizeof range);
        verify(align + runs4 + w * 32 + 11, 10);
    }
    for (unsigned w = 0; w < pairs; ++w) {
        uint32_t range[] = {w % 8, 16};
        feed(range, sizeof range);
        verify(align + borders + w * 32 + range[0], 18);
    }
    for (unsigned w = 0; w < brackets; ++w) {
        uint32_t range[] = {13, 6};
        feed(range, sizeof range);
        verify(align + flank + w * 32 + range[0], 8);
    }
    for (unsigned w = 0; w < pairs; ++w) {
        uint32_t range[] = {6, 10};
        feed(range, sizeof range);
        verify(align + reflected + w * 32 + range[0], 12);
    }
    for (unsigned w = 0; w < pairs; ++w) {
        uint32_t range[] = {7, 16};
        feed(range, sizeof range);
        verify(align + stripes + w * 32 + 7, 18);
    }
    for (unsigned w = 0; w < patterns; ++w) {
        uint32_t range[] = {11, 16};
        feed(range, sizeof range);
        verify(align + tags + w * 32 + 11, 18);
    }
    for (unsigned w = 0; w < patterns; ++w) {
        uint32_t range[] = {13, 17};
        feed(range, sizeof range);
        verify(align + tails + w * 32 + 13, 19);
    }
    for (unsigned w = 0; w < patterns; ++w) {
        uint32_t range[] = {7, 15};
        feed(range, sizeof range);
        verify(align + gaps + w * 32 + 7, 17);
    }
    for (unsigned w = 0; w < patterns; ++w) {
        uint32_t range[] = {w % 8, 23};
        feed(range, sizeof range);
        verify(align + split + w * 32 + range[0], 25);
    }
    for (unsigned w = 0; w < patterns; ++w) {
        uint32_t range[] = {w % 8, 19};
        feed(range, sizeof range);
        verify(align + stagger + w * 32 + range[0], 21);
    }
    for (unsigned w = 0; w < patterns; ++w) {
        uint32_t range[] = {w % 8, 20};
        feed(range, sizeof range);
        verify(align + chunks + w * 32 + range[0], 22);
    }
    for (unsigned w = 0; w < patterns; ++w) {
        uint32_t range[] = {w % 16, 32};
        feed(range, sizeof range);
        verify(align + paired + w * 64 + range[0], 34);
    }
    for (unsigned w = 0; w < patterns; ++w) {
        uint32_t range[] = {w % 16, 32};
        feed(range, sizeof range);
        verify(align + toggles + w * 64 + range[0], 34);
    }
    for (unsigned w = 0; w < patterns; ++w) {
        uint32_t range[] = {w % 16, 31};
        feed(range, sizeof range);
        verify(align + odd + w * 64 + range[0], 33);
    }
    for (unsigned w = 0; w < patterns; ++w) {
        uint32_t range[] = {w % 16, 33};
        feed(range, sizeof range);
        verify(align + halves + w * 64 + range[0], 35);
    }
    for (unsigned w = 0; w < patterns; ++w) {
        uint32_t range[] = {w % 16, 34};
        feed(range, sizeof range);
        verify(align + edges + w * 64 + range[0], 36);
    }
    /* Reuse the edge slots after checking their original contents.
       A hit toggles the running parity. A three-byte separator shifts
       each parity flag three lanes past its corresponding input. */
    for (unsigned w = 0; w < patterns; ++w) {
        unsigned char *p = source + align + edges + w * 64 + w % 16;
        p[0] = 255;
        p[17] = '[';
        p[18] = 0;
        p[19] = ']';
        p[36] = ':';
        unsigned parity = 0;
        for (unsigned j = 0; j < 16; ++j) {
            unsigned bit = (w >> j) & 1;
            parity ^= bit;
            p[1 + j] = bit ? hits[j] : hits[j] | 128;
            p[20 + j] = parity ? hits[15 - j] : misses[15 - j];
        }
    }
    memset(flags, 0xff, sizeof flags);
    run();
    for (unsigned w = 0; w < patterns; ++w) {
        uint32_t range[] = {w % 16, 35};
        feed(range, sizeof range);
        verify(align + edges + w * 64 + range[0], 37);
    }
    /* Compare each mask with the circular majority of each bit and
       its two neighbors. Separate the two runs with adjacent classes
       and set the high bit on every miss in the second run. */
    for (unsigned w = 0; w < patterns; ++w) {
        unsigned char *p = source + align + edges + w * 64 + w % 16;
        p[0] = ';';
        memcpy(p + 17, "(,\t\"\0)", 6);
        p[39] = 255;
        for (unsigned j = 0; j < 16; ++j) {
            unsigned bit = w >> j & 1;
            unsigned left = w >> ((j + 15) % 16) & 1;
            unsigned right = w >> ((j + 1) % 16) & 1;
            p[1 + j] = bit ? hits[j] : misses[j];
            p[23 + j] = left + bit + right >= 2 ? hits[j] : hits[j] | 128;
        }
    }
    memset(flags, 0xff, sizeof flags);
    run();
    for (unsigned w = 0; w < patterns; ++w) {
        uint32_t range[] = {w % 16, 38};
        feed(range, sizeof range);
        verify(align + edges + w * 64 + range[0], 40);
    }
    /* Flag a lane in the second mask only if it hits in the first
       mask and misses one word away. An odd separator shifts all
       those surviving delimiters by one lane within the word. */
    for (unsigned w = 0; w < patterns; ++w) {
        unsigned char *p = source + align + edges + w * 64 + w % 16;
        p[0] = 255;
        memcpy(p + 17, "]\0(\t,\") [", 9);
        p[42] = ':';
        for (unsigned j = 0; j < 16; ++j) {
            unsigned bit = w >> j & 1;
            unsigned other = w >> (j ^ 8) & 1;
            p[1 + j] = bit ? hits[j] : misses[j];
            p[26 + j] = bit && !other ? hits[j] : hits[j] | 128;
        }
    }
    memset(flags, 0xff, sizeof flags);
    run();
    for (unsigned w = 0; w < patterns; ++w) {
        uint32_t range[] = {w % 16, 41};
        feed(range, sizeof range);
        verify(align + edges + w * 64 + range[0], 43);
    }
    /* Place the running parity of each delimiter mask 29 bytes
       later. A hit toggles the parity until the next hit, even
       when they lie on opposite sides of a word boundary. */
    for (unsigned w = 0; w < patterns; ++w) {
        unsigned char *p = source + align + edges + w * 64 + w % 16;
        p[0] = 0;
        memcpy(p + 17, hits + 2, 13);
        p[46] = ';';
        unsigned parity = 0;
        for (unsigned j = 0; j < 16; ++j) {
            unsigned bit = w >> j & 1;
            parity ^= bit;
            p[1 + j] = bit ? hits[j] : misses[j];
            p[30 + j] = parity ? hits[j] : hits[j] | 128;
        }
    }
    memset(flags, 0xff, sizeof flags);
    run();
    for (unsigned w = 0; w < patterns; ++w) {
        uint32_t range[] = {w % 16, 45};
        feed(range, sizeof range);
        verify(align + edges + w * 64 + range[0], 47);
    }
    /* Mark transitions between adjacent bits of each circular mask
       31 bytes after the corresponding delimiter. Include a full run
       of ordinary bytes and a NUL immediately after the second mask. */
    for (unsigned w = 0; w < patterns; ++w) {
        unsigned char *p = source + align + edges + w * 64 + w % 16;
        p[0] = '[';
        memcpy(p + 17, misses, 15);
        p[48] = 0;
        for (unsigned j = 0; j < 16; ++j) {
            unsigned bit = w >> j & 1;
            unsigned next = w >> ((j + 1) % 16) & 1;
            p[1 + j] = bit ? hits[j] : misses[j];
            p[32 + j] = bit != next ? hits[j] : hits[j] | 128;
        }
    }
    memset(flags, 0xff, sizeof flags);
    run();
    for (unsigned w = 0; w < patterns; ++w) {
        uint32_t range[] = {w % 16, 47};
        feed(range, sizeof range);
        verify(align + edges + w * 64 + range[0], 49);
    }
    /* Keep only the final delimiter of each run of at least two
       hits on the circular mask. Shift these run ends by 27 bytes
       and replace all remaining lanes with high-bit aliases. */
    for (unsigned w = 0; w < patterns; ++w) {
        unsigned char *p = source + align + edges + w * 64 + w % 16;
        p[0] = '}';
        memcpy(p + 17, hits, 11);
        p[44] = 255;
        for (unsigned j = 0; j < 16; ++j) {
            unsigned prev = w >> ((j + 15) % 16) & 1;
            unsigned bit = w >> j & 1;
            unsigned next = w >> ((j + 1) % 16) & 1;
            p[1 + j] = bit ? hits[j] : misses[j];
            p[28 + j] = prev && bit && !next ? hits[j] : hits[j] | 128;
        }
    }
    memset(flags, 0xff, sizeof flags);
    run();
    for (unsigned w = 0; w < patterns; ++w) {
        uint32_t range[] = {w % 16, 43};
        feed(range, sizeof range);
        verify(align + edges + w * 64 + range[0], 45);
    }
    /* Fill single holes between adjacent runs on the circular mask.
       Compare the original and filled masks thirty bytes apart with
       high-bit lookalikes in every remaining hole. */
    for (unsigned w = 0; w < patterns; ++w) {
        unsigned char *p = source + align + edges + w * 64 + w % 16;
        p[0] = '{';
        memcpy(p + 17, misses, 14);
        p[47] = 128;
        for (unsigned j = 0; j < 16; ++j) {
            unsigned prev = w >> ((j + 15) % 16) & 1;
            unsigned bit = w >> j & 1;
            unsigned next = w >> ((j + 1) % 16) & 1;
            p[1 + j] = bit ? hits[j] : misses[j];
            p[31 + j] = bit || (prev && next) ? hits[j] : hits[j] | 128;
        }
    }
    memset(flags, 0xff, sizeof flags);
    run();
    for (unsigned w = 0; w < patterns; ++w) {
        uint32_t range[] = {w % 16, 46};
        feed(range, sizeof range);
        verify(align + edges + w * 64 + range[0], 48);
    }
    /* Majority-filter each circular delimiter mask. A single hit
       vanishes and a single gap closes. Separate input and output
       with a run of delimiters and vary the alignment. */
    for (unsigned w = 0; w < patterns; ++w) {
        unsigned char *p = source + align + edges + w * 64 + w % 16;
        p[0] = ';';
        memcpy(p + 17, hits, 15);
        p[48] = 255;
        for (unsigned j = 0; j < 16; ++j) {
            unsigned prev = w >> ((j + 15) % 16) & 1;
            unsigned bit = w >> j & 1;
            unsigned next = w >> ((j + 1) % 16) & 1;
            p[1 + j] = bit ? hits[j] : misses[j];
            p[32 + j] = prev + bit + next >= 2 ? hits[j] : hits[j] | 128;
        }
    }
    memset(flags, 0xff, sizeof flags);
    run();
    for (unsigned w = 0; w < patterns; ++w) {
        uint32_t range[] = {w % 16, 47};
        feed(range, sizeof range);
        verify(align + edges + w * 64 + range[0], 49);
    }
    /* Mark the beginning of each run of at least three delimiters.
       Include runs that cross the ends of the circular mask. */
    for (unsigned w = 0; w < patterns; ++w) {
        unsigned char *p = source + align + edges + w * 64 + w % 16;
        p[0] = 0;
        memcpy(p + 17, "0,1:2;3\"", 8);
        p[41] = 255;
        uint32_t twice = w | (w << 16);
        for (unsigned j = 0; j < 16; ++j) {
            unsigned bits = twice >> ((j + 15) % 16) & 15;
            p[1 + j] = w & (1u << j) ? hits[j] : misses[j];
            p[25 + j] = bits == 14 ? hits[j] : hits[j] | 128;
        }
    }
    memset(flags, 0xff, sizeof flags);
    run();
    for (unsigned w = 0; w < patterns; ++w) {
        uint32_t range[] = {w % 16, 40};
        feed(range, sizeof range);
        verify(align + edges + w * 64 + range[0], 42);
    }
    /* Mark both bytes in gaps of exactly two misses between hits.
       Rotate across the seam and mix ASCII and high-bit lookalikes. */
    for (unsigned w = 0; w < patterns; ++w) {
        unsigned char *p = source + align + edges + w * 64 + w % 16;
        p[0] = 255;
        memcpy(p + 17, "(x);y", 5);
        p[38] = ':';
        uint32_t twice = w | (w << 16);
        for (unsigned j = 0; j < 16; ++j) {
            unsigned bits = twice >> ((j + 14) % 16) & 31;
            p[1 + j] = w & (1u << j) ? hits[j] : misses[j];
            p[22 + j] = (bits & 15) == 9 || (bits >> 1) == 9 ? hits[j] : hits[j] | 128;
        }
    }
    memset(flags, 0xff, sizeof flags);
    run();
    for (unsigned w = 0; w < patterns; ++w) {
        uint32_t range[] = {w % 16, 37};
        feed(range, sizeof range);
        verify(align + edges + w * 64 + range[0], 39);
    }
    /* Mark the centers of alternating triples, including the two
       that wrap around. At other sites set the same byte's high bit. */
    for (unsigned w = 0; w < patterns; ++w) {
        unsigned char *p = source + align + edges + w * 64 + w % 16;
        p[0] = ',';
        memcpy(p + 17, "a\t(x):z", 7);
        p[40] = 255;
        uint32_t twice = w | (w << 16);
        for (unsigned j = 0; j < 16; ++j) {
            unsigned triple = twice >> ((j + 15) % 16) & 7;
            p[1 + j] = w & (1u << j) ? hits[j] : misses[j];
            p[24 + j] = triple == 2 || triple == 5 ? hits[j] : hits[j] | 128;
        }
    }
    memset(flags, 0xff, sizeof flags);
    run();
    for (unsigned w = 0; w < patterns; ++w) {
        uint32_t range[] = {w % 16, 39};
        feed(range, sizeof range);
        verify(align + edges + w * 64 + range[0], 41);
    }
    /* Compare a circular class mask with its run boundaries. Each
       transition contributes a delimiter even when the current byte
       is a miss. Keep the separator and both neighbors in the oracle. */
    for (unsigned w = 0; w < patterns; ++w) {
        unsigned char *p = source + align + edges + w * 64 + w % 16;
        p[0] = '\t';
        memcpy(p + 17, "[x]\r\n;:", 7);
        p[40] = 0;
        unsigned changes = w ^ ((w << 1) | (w >> 15));
        for (unsigned j = 0; j < 16; ++j) {
            p[1 + j] = w & (1u << j) ? hits[j] : misses[j];
            p[24 + j] = changes & (1u << j) ? hits[15 - j] : hits[15 - j] | 128;
        }
    }
    memset(flags, 0xff, sizeof flags);
    run();
    for (unsigned w = 0; w < patterns; ++w) {
        uint32_t range[] = {w % 16, 39};
        feed(range, sizeof range);
        verify(align + edges + w * 64 + range[0], 41);
    }
    /* Alternate the class mask with its running parity, separated by
       an embedded zero. The parity chain crosses both 16-byte lanes. */
    for (unsigned w = 0; w < patterns; ++w) {
        unsigned char *p = source + align + edges + w * 64 + w % 16;
        unsigned parity = 0;
        p[0] = '{';
        p[17] = 0;
        p[34] = '}';
        for (unsigned j = 0; j < 16; ++j) {
            unsigned bit = w >> j & 1;
            parity ^= bit;
            p[j + 1] = bit ? hits[j] : misses[j];
            p[j + 18] = parity ? hits[15 - j] : hits[15 - j] | 128;
        }
    }
    memset(flags, 0xff, sizeof flags);
    run();
    for (unsigned w = 0; w < patterns; ++w) {
        uint32_t range[] = {w % 16, 33};
        feed(range, sizeof range);
        verify(align + edges + w * 64 + range[0], 35);
    }
    /* Compare every class mask with its circular transitions, mirrored
       across a quote. A change sets the high bit of the matching byte. */
    for (unsigned w = 0; w < patterns; ++w) {
        unsigned char *p = source + align + edges + w * 64 + (w >> 8) % 16;
        p[0] = '[';
        p[17] = '"';
        p[34] = 0;
        p[35] = ']';
        unsigned previous = w >> 15;
        for (unsigned j = 0; j < 16; ++j) {
            unsigned bit = w >> j & 1;
            p[1 + j] = bit ? hits[j] : misses[j];
            p[33 - j] = hits[j] | ((bit ^ previous) << 7);
            previous = bit;
        }
    }
    memset(flags, 0xff, sizeof flags);
    run();
    for (unsigned w = 0; w < patterns; ++w) {
        uint32_t range[] = {(w >> 8) % 16, 34};
        feed(range, sizeof range);
        verify(align + edges + w * 64 + range[0], 36);
    }
    finish_cases();
}
