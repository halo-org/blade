#include "../quicksort.c"
#include "cases.h"

static int compare(const void *lhs, const void *rhs) {
    uint64_t a = *(const uint64_t *)lhs, b = *(const uint64_t *)rhs;
    return (a > b) - (a < b);
}

static void compare_window(uint32_t first, uint32_t n, uint32_t length) {
    static uint64_t ref[count];
    check(first <= length && n <= length - first && length <= count, "sort window");
    uint32_t range[] = {first, n, length};
    memcpy(ref, data, length * sizeof *ref);
    feed(range, sizeof range);
    feed(data, length * sizeof *data);
    sort(data + first, n);
    qsort(ref + first, n, sizeof *ref, compare);
    check(!memcmp(ref, data, length * sizeof *ref), "whole sort window vs qsort");
    complete(data, length * sizeof *data);
}

static void compare_range(uint32_t n) {
    data[0] = UINT64_MAX;
    data[n + 1] = 0;
    compare_window(1, n, n + 2);
}

/* Both insertion limits (Blade 15, C 20) and the first two widths
   beyond each. Vary all ten runs independently, including equal
   samples, and move the window through all eight cache-line positions. */
static void cutoffs(void) {
    const uint32_t widths[] = {15, 16, 17, 20, 21, 22};
    for (unsigned w = 0; w < sizeof widths / sizeof *widths; ++w) {
        uint32_t n = widths[w];
        for (unsigned mask = 0; mask < 1024; ++mask) {
            unsigned first = mask % 8;
            unsigned length = first + n + (mask / 8) % 8;
            for (unsigned i = 0; i < length; ++i) data[i] = UINT64_MAX - i;
            for (unsigned i = 0; i < n; ++i) {
                unsigned bit = 10 * i / n;
                data[first + i] = (mask >> bit) & 1 ? UINT64_MAX : INT64_MAX;
            }
            compare_window(first, n, length);
        }
    }
    /* Empty slices include a one-past pointer and a nonempty suffix. */
    for (unsigned i = 0; i <= 8; ++i) compare_window(i, 0, 8);
    for (uint32_t n = 65535; n <= 65537; ++n) {
        for (unsigned i = 0; i < n; ++i) data[i] = ((uint64_t)(i ^ 32768) << 32) | 1;
        compare_window(0, n, n);
    }
    for (unsigned i = 0; i < count; ++i)
        data[i] = (i % 9 ? UINT64_MAX : 0) ^ (i % 67);
    compare_window(0, count, count);
}

static void exercise(uint32_t n, uint64_t *seed) {
    uint64_t adversarial = n + 73;
    for (unsigned mode = 0; mode < 16; ++mode) {
        for (uint32_t i = 0; i < n; ++i) {
            uint64_t r = random64(mode < 8 ? seed : &adversarial);
            /* Pin either median-of-three sample set to an endpoint of
               the key domain, or force a partition with one outlier. */
            int outer = !i || i == n / 2 || i == n - 1;
            int inner = i == n / 2 || i == n / 2 - n / 4 || i == n / 2 + n / 4;
            uint64_t cases[] = {i, n - i, UINT64_MAX, r % 4, r, i % 17,
                                i < n / 2 ? i : n - i, (i % 2 ? UINT64_MAX : 0) ^ i,
                                0, i == n / 2 ? UINT64_MAX : 0, i ? UINT64_MAX : 0,
                                outer ? 0 : r, outer ? UINT64_MAX : r,
                                inner ? 0 : r, inner ? UINT64_MAX : r,
                                UINT64_MAX - (i % 31)};
            data[i + 1] = cases[mode];
        }
        compare_range(n);
    }
}

/* Keep the generator separate from the slice the sort overwrites. */
static void permutations(uint64_t *keys, unsigned pos, unsigned n) {
    if (pos == n) {
        if (n == 7) {
            memcpy(data + 1, keys, n * sizeof *keys);
            compare_range(n);
        } else {
            /* Both sorts partition at width 21. Place the eight keys at
               the pivot samples and their neighbors among equal keys. */
            const unsigned slots[] = {0, 1, 5, 9, 10, 11, 15, 20};
            check(n == 8, "pivot sample count");
            for (unsigned j = 1; j <= 21; ++j) data[j] = INT64_MAX;
            for (unsigned j = 0; j < n; ++j) data[slots[j] + 1] = keys[j];
            compare_range(21);
        }
        return;
    }
    for (unsigned i = pos; i < n; ++i) {
        uint64_t saved = keys[pos];
        keys[pos] = keys[i];
        keys[i] = saved;
        permutations(keys, pos + 1, n);
        keys[i] = keys[pos];
        keys[pos] = saved;
    }
}

/* Exercise equal, low and high keys at all eight landmarks independently.
   Move the pivot samples among duplicate runs near both insertion cutoffs. */
static void landmarks(void) {
    const unsigned widths[] = {14, 16, 20, 23};
    const uint64_t values[] = {0x1234, UINT64_C(0x8000000000001234), UINT64_C(0xffffffff00001234)};
    for (unsigned w = 0; w < sizeof widths / sizeof *widths; ++w) {
        unsigned n = widths[w];
        unsigned at[] = {0, 1, n / 4, n / 2 - 1, n / 2, n / 2 + 1, n - 2, n - 1};
        for (unsigned word = 0; word < 6561; ++word) {
            for (unsigned i = 0; i < n; ++i) data[i + 1] = values[i % 3];
            unsigned digits = word;
            for (unsigned j = 0; j < 8; ++j, digits /= 3) data[at[j] + 1] = values[digits % 3];
            compare_range(n);
        }
    }
}

int main(int argc, char **argv) {
    begin_cases(argc, argv);
    uint64_t seed = 42;
    for (uint32_t n = 0; n <= 257; ++n) exercise(n, &seed);
    for (uint32_t n = 1023; n <= 1025; ++n) exercise(n, &seed);
    exercise(4096, &seed);
    for (uint32_t n = 2047; n <= 2049; ++n) exercise(n, &seed);
    for (uint32_t n = 4094; n <= 4095; ++n) exercise(n, &seed);
    uint64_t edges[] = {0, 1, UINT32_MAX, UINT64_C(1) << 32,
                        INT64_MAX, UINT64_C(1) << 63, UINT64_MAX};
    permutations(edges, 0, 7);
    /* Every ternary word of length seven. Equal low halves expose any
       accidental truncation, including comparisons across the sign bit. */
    for (unsigned word = 0; word < 2187; ++word) {
        unsigned digits = word;
        for (int i = 1; i <= 7; ++i, digits /= 3)
            data[i] = UINT32_MAX | ((uint64_t)(digits % 3) << 62);
        compare_range(7);
    }
    cutoffs();
    landmarks();
    uint64_t samples[] = {0, 1, UINT32_MAX, UINT64_C(1) << 32, INT64_MAX,
                          UINT64_C(1) << 63, UINT64_MAX - 1, UINT64_MAX};
    permutations(samples, 0, 8);
    /* All eight-key words over a four-key alphabet. Compare both the
       low bit and the unsigned sign bit independently in insertion sort. */
    for (unsigned word = 0; word < 65536; ++word) {
        for (unsigned i = 0; i < 8; ++i) {
            unsigned digit = (word >> (2 * i)) & 3;
            data[i + 1] = UINT64_C(0x1234567800000000) | ((uint64_t)(digit >> 1) << 63) |
                          (digit & 1);
        }
        compare_range(8);
    }
    /* At Blade's first partition width, enumerate every binary input.
       Adjacent keys on either side of 2^32 have reversed low halves. */
    for (unsigned word = 0; word < 65536; ++word) {
        for (unsigned i = 0; i < 16; ++i)
            data[i + 1] = (uint64_t)UINT32_MAX + ((word >> i) & 1);
        compare_range(16);
    }
    /* At the next, odd partition width vary the center, endpoints and
       both flanks independently across the unsigned sign boundary. */
    for (unsigned word = 0; word < 131072; ++word) {
        for (unsigned i = 0; i < 17; ++i)
            data[i + 1] = (uint64_t)INT64_MAX + ((word >> i) & 1);
        compare_range(17);
    }
    /* At width 22 both implementations partition. Each left-hand key
       has an unequal partner at its mirrored position, but all pairs
       share just three values with identical low halves. */
    const uint64_t high[] = {0, (uint64_t)INT32_MAX << 32, UINT64_C(1) << 63};
    for (unsigned word = 0; word < 177147; ++word) {
        unsigned digits = word;
        for (unsigned i = 0; i < 11; ++i, digits /= 3) {
            data[i + 1] = high[digits % 3] | 1;
            data[22 - i] = high[(digits + 1) % 3] | 1;
        }
        compare_range(22);
    }
    /* At width 21 force opposite pivots regardless of the middle key.
       C samples both ends, Blade both quarter points. Exhaust all words
       over the adjacent keys below and above the 32-bit carry. */
    for (unsigned word = 0; word < 131072; ++word) {
        unsigned bits = word;
        data[1] = data[21] = UINT64_MAX;
        data[6] = data[16] = 0;
        for (unsigned i = 2; i <= 20; ++i) {
            if (i == 6 || i == 16) continue;
            data[i] = (uint64_t)UINT32_MAX + (bits & 1);
            bits >>= 1;
        }
        compare_range(21);
    }
    /* Each adjacent pair straddles an unsigned comparison boundary.
       Reverse pairs independently, then repeat with identical high halves
       so the low half alone must decide which member comes first. */
    for (unsigned pass = 0; pass < 2; ++pass) {
        uint64_t bit = UINT64_C(1) << (pass ? 31 : 63);
        for (unsigned word = 0; word < 65536; ++word) {
            for (unsigned i = 0; i < 16; ++i) {
                unsigned flip = (word >> i) & 1;
                data[1 + 2 * i + flip] = bit - 1 - i;
                data[2 + 2 * i - flip] = bit + i;
            }
            compare_range(32);
        }
    }
    /* Pin both median samples at the sign boundary. Vary every
       remaining key independently while moving the guarded window
       through all eight starting positions in a cache line. */
    const uint64_t pivot = UINT64_C(1) << 63;
    for (unsigned word = 0; word < 131072; ++word) {
        unsigned first = 1 + word % 8, bits = word;
        for (unsigned i = 0; i < 31; ++i) data[i] = i < first ? UINT64_MAX : 0;
        for (unsigned i = 0; i < 22; ++i) {
            if (i == 0 || i == 6 || i == 11 || i == 16 || i == 21) {
                data[first + i] = pivot;
            } else {
                data[first + i] = bits & 1 ? pivot + 1 : pivot - 1;
                bits >>= 1;
            }
        }
        compare_window(first, 22, 31);
    }
    /* Leave all pivot samples free at width 23. Pin three high keys
       on the left and three low keys on the right. The other keys
       differ only across the sign boundary of the low word. */
    for (unsigned word = 0; word < 131072; ++word) {
        unsigned bits = word;
        for (unsigned i = 0; i < 23; ++i) {
            if (i == 1 || i == 4 || i == 7) data[i + 1] = UINT64_MAX;
            else if (i == 15 || i == 18 || i == 21) data[i + 1] = 0;
            else {
                data[i + 1] = UINT64_C(0x1234567880000000) - (bits & 1);
                bits >>= 1;
            }
        }
        compare_range(23);
    }
    /* Pair positions half a window apart. One key in each pair equals
       the unsigned midpoint. The other alternates above and below it.
       Exhaust the choices of which half receives each equal key. */
    for (unsigned word = 0; word < 131072; ++word) {
        for (unsigned i = 0; i < 17; ++i) {
            unsigned shift = 17 * ((word >> i) & 1);
            data[1 + i + shift] = pivot;
            data[18 + i - shift] = i % 2 ? pivot + i + 1 : pivot - i - 1;
        }
        compare_range(34);
    }
    /* Both median samplers see the true median at width 35. Reverse
       mirrored pairs independently to vary which elements need to
       cross the partition without changing the pivot or either rank. */
    for (unsigned word = 0; word < 131072; ++word) {
        data[18] = pivot;
        for (unsigned i = 0; i < 17; ++i) {
            uint64_t distance = i + 1;
            unsigned swap = (word >> i) & 1;
            data[1 + i] = swap ? pivot + distance : pivot - distance;
            data[35 - i] = swap ? pivot - distance : pivot + distance;
        }
        compare_range(35);
    }
    /* At width 39 force both samplers to choose UINT64_MAX. Blade
       cannot split again at pivot + 1. Keep exactly 17 smaller keys
       and vary which side of the pivot holds each one. */
    for (unsigned word = 0; word < 131072; ++word) {
        unsigned bits = word;
        data[1] = data[11] = data[20] = data[29] = data[39] = UINT64_MAX;
        for (unsigned i = 1; i < 19; ++i) {
            if (i == 10) continue;
            uint64_t key = pivot - 10 + i;
            data[1 + i] = bits & 1 ? key : UINT64_MAX;
            data[39 - i] = bits & 1 ? UINT64_MAX : key;
            bits >>= 1;
        }
        compare_range(39);
    }
    /* Force the C endpoint median below the unsigned midpoint and the
       Blade quarter-point median above it. Mirror 17 independent pairs
       around the fixed samples. */
    for (unsigned word = 0; word < 131072; ++word) {
        unsigned bits = word;
        data[1] = data[40] = pivot - 1;
        data[11] = data[31] = pivot + 1;
        data[10] = 0;
        data[30] = UINT64_MAX;
        for (unsigned i = 2; i <= 20; ++i) {
            if (i == 10 || i == 11) continue;
            data[i] = bits & 1 ? pivot + i : pivot - i;
            data[41 - i] = bits & 1 ? pivot - i : pivot + i;
            bits >>= 1;
        }
        compare_range(40);
    }
    /* Force the minimum as both medians. Exactly 19 nonzero keys
       remain after excluding the zero run, between the two insertion
       cutoffs. Place one nonzero in each of 17 mirrored pairs. */
    for (unsigned word = 0; word < 131072; ++word) {
        unsigned bits = word;
        data[1] = data[11] = data[21] = data[31] = data[41] = 0;
        data[2] = data[40] = UINT64_MAX;
        for (unsigned i = 3; i <= 20; ++i) {
            if (i == 11) continue;
            uint64_t key = i % 2 ? pivot - i : pivot + i;
            data[i] = bits & 1 ? key : 0;
            data[42 - i] = bits & 1 ? 0 : key;
            bits >>= 1;
        }
        compare_range(41);
    }
    /* C samples the two endpoints and the middle, so its pivot is
       fixed. The Blade quarter samples are a mirrored pair. Choose
       zero, one or two high keys per pair, giving every ternary word
       a different multiset and varying the pivot on either side. */
    for (unsigned word = 0; word < 177147; ++word) {
        unsigned digits = word;
        data[1] = 0;
        data[13] = pivot;
        data[25] = UINT64_MAX;
        for (unsigned i = 2; i <= 12; ++i, digits /= 3) {
            unsigned high_count = digits % 3;
            data[i] = high_count ? pivot + i : pivot - i;
            data[26 - i] = high_count == 2 ? pivot + i : pivot - i;
        }
        compare_range(25);
    }
    /* Force both medians to the first key above UINT32_MAX. Each
       mirrored pair independently joins the low, equal or high run.
       Either strict partition can have any even size from 0 to 22,
       crossing both insertion limits without changing the pivot. */
    const uint64_t carry = UINT64_C(1) << 32;
    for (unsigned word = 0; word < 177147; ++word) {
        unsigned digits = word;
        data[1] = data[8] = data[14] = data[20] = data[27] = carry;
        for (unsigned i = 2; i < 14; ++i) {
            if (i == 8) continue;
            unsigned side = digits % 3;
            data[i] = data[28 - i] = side == 0 ? carry - i : side == 1 ? carry : carry + i;
            digits /= 3;
        }
        compare_range(27);
    }
    /* Put the two medians on opposite sides of the sign bit. The C
       endpoint samples select split + 1, while Blade's inner samples
       select split - 1. Vary each pair between the partitions and
       equal runs at both pivots, with reversed pairs in the latter. */
    const uint64_t split = UINT64_C(1) << 63;
    for (unsigned word = 0; word < 177147; ++word) {
        data[1] = split + 1;
        data[8] = split - 2;
        data[14] = split;
        data[20] = split - 1;
        data[27] = split + 2;
        unsigned digits = word;
        for (unsigned j = 2; j < 14; ++j) {
            if (j == 8) continue;
            unsigned side = digits % 3;
            uint64_t low = split - j - 1, high = split + j + 1;
            data[j] = side == 0 ? low : side == 1 ? split + 1 : high;
            data[28 - j] = side == 1 ? split - 1 : data[j];
            digits /= 3;
        }
        compare_range(27);
    }
    /* The endpoint samples force C to choose the largest key. The
       inner samples force Blade to choose the smallest. Each pair
       contributes a distinct interior key and either another copy
       of it or a tie at one of the two extremes. */
    for (unsigned word = 0; word < 177147; ++word) {
        data[1] = data[28] = UINT64_MAX;
        data[8] = data[22] = 0;
        data[2] = split + 1;
        data[15] = split;
        unsigned digits = word;
        for (unsigned j = 3; j <= 14; ++j) {
            if (j == 8) continue;
            uint64_t key = j % 2 ? split + j : split - j;
            data[j] = digits % 3 == 0 ? 0 : key;
            data[30 - j] = digits % 3 == 2 ? UINT64_MAX : key;
            digits /= 3;
        }
        compare_range(28);
    }
    /* C's outer samples straddle the high bit. Blade's inner pair
       may also straddle it, or tie below it. Exercise each mirrored
       pair as an ascending pair, a descending pair or a duplicate. */
    for (unsigned word = 0; word < 177147; ++word) {
        data[1] = split + 13;
        data[13] = 0;
        data[14] = split - 1;
        data[15] = split;
        data[16] = split + 1;
        data[17] = UINT64_MAX;
        data[29] = split - 13;
        unsigned digits = word;
        for (unsigned j = 2; j <= 12; ++j) {
            data[j] = digits % 3 == 1 ? split + j : split - j;
            data[30 - j] = digits % 3 == 0 ? split + j : split - j;
            digits /= 3;
        }
        compare_range(29);
    }
    /* Straddle the carry into the high word with two different
       pivots. C samples the endpoints, Blade the inner quarters.
       Vary how many pairs touch either pivot or meet in between. */
    for (unsigned word = 0; word < 177147; ++word) {
        data[1] = data[31] = data[15] = carry - 1;
        data[9] = data[23] = data[17] = carry + 1;
        data[8] = 0;
        data[16] = carry;
        data[24] = UINT64_MAX;
        unsigned digits = word;
        for (unsigned j = 2; j <= 14; ++j) {
            if (j == 8 || j == 9) continue;
            unsigned side = digits % 3;
            data[j] = side == 0 ? carry - j : side == 1 ? carry : carry + 1;
            data[32 - j] = side == 0 ? carry - 1 : side == 1 ? carry : carry + j;
            digits /= 3;
        }
        compare_range(31);
    }
    /* Both pivots and the center have identical low words. The outer
       samples select the larger pivot, the inner samples the smaller.
       Each mirrored pair ties a pivot or straddles both. */
    for (unsigned word = 0; word < 177147; ++word) {
        data[1] = data[33] = split + carry;
        data[9] = data[25] = split - carry;
        data[8] = 0;
        data[26] = UINT64_MAX;
        data[10] = data[17] = data[24] = split;
        data[16] = split + 1;
        data[18] = split - 1;
        unsigned digits = word;
        for (unsigned j = 2; j <= 15; ++j) {
            if (j >= 8 && j <= 10) continue;
            unsigned side = digits % 3;
            data[j] = split + (side == 0 ? carry : j * carry);
            data[34 - j] = split - (side == 2 ? carry : j * carry);
            digits /= 3;
        }
        compare_range(33);
    }
    /* Force the two median filters to opposite sides of the sign bit.
       Each pair either ties its nearer sample or crosses the pivot
       interval in one of two directions. Include both unsigned limits. */
    for (unsigned word = 0; word < 177147; ++word) {
        data[1] = data[35] = split - 1;
        data[10] = data[26] = split + 1;
        data[14] = data[22] = data[18] = split;
        data[15] = UINT64_MAX;
        data[21] = 0;
        data[16] = data[20] = split - 1;
        data[17] = data[19] = split + 1;
        unsigned digits = word;
        for (unsigned j = 2; j <= 13; ++j) {
            if (j == 10) continue;
            unsigned side = digits % 3;
            data[j] = side == 0 ? split - j : side == 1 ? split - 1 : split + j;
            data[36 - j] = side == 0 ? split + j : side == 1 ? split + 1 : split - j;
            digits /= 3;
        }
        compare_range(35);
    }
    /* The outer samples choose the largest key. The quarter samples
       choose zero, so Blade's strict partition is empty. Vary each
       remaining pair between the two orders of the extreme keys and
       a pair straddling the unsigned midpoint. */
    for (unsigned word = 0; word < 177147; ++word) {
        data[1] = data[27] = UINT64_MAX;
        data[8] = data[20] = 0;
        data[14] = split;
        unsigned digits = word;
        for (unsigned j = 2; j < 14; ++j) {
            if (j == 8) continue;
            unsigned side = digits % 3;
            data[j] = side == 0 ? 0 : side == 1 ? UINT64_MAX : split - j;
            data[28 - j] = side == 0 ? UINT64_MAX : side == 1 ? 0 : split + j;
            digits /= 3;
        }
        compare_range(27);
    }
    /* Give C a zero pivot and Blade an all-ones pivot. Independently
       vary eleven pairs between copies of either pivot and two keys
       on opposite sides of the unsigned midpoint. */
    for (unsigned word = 0; word < 177147; ++word) {
        data[1] = data[29] = 0;
        data[8] = data[22] = UINT64_MAX;
        data[14] = UINT64_MAX - 1;
        data[15] = split;
        data[16] = 1;
        unsigned digits = word;
        for (unsigned j = 2; j < 14; ++j) {
            if (j == 8) continue;
            unsigned side = digits % 3;
            data[j] = side == 0 ? 0 : side == 1 ? UINT64_MAX : split - j;
            data[30 - j] = side == 0 ? 0 : side == 1 ? UINT64_MAX : split + j;
            digits /= 3;
        }
        compare_range(29);
    }
    /* Offset an even window by two keys. Force the outer and quarter
       samples to choose pivots just below and above the sign bit.
       Each reflected pair ties one pivot or spans a whole low word. */
    for (unsigned word = 0; word < 177147; ++word) {
        uint64_t *a = data + 2;
        data[0] = data[34] = UINT64_MAX;
        data[1] = data[35] = 0;
        a[0] = a[31] = a[15] = split - 1;
        a[8] = a[24] = split + 1;
        a[7] = a[16] = a[23] = split;
        a[14] = UINT64_MAX;
        a[17] = 0;
        unsigned digits = word;
        for (unsigned j = 1; j <= 13; ++j) {
            if (j == 7 || j == 8) continue;
            unsigned side = digits % 3;
            a[j] = side == 0 ? split - 1 : side == 1 ? split - j - 2 : split + carry + j;
            a[31 - j] = side == 0 ? split + j + 2 : side == 1 ? split + 1 : split - carry - j;
            digits /= 3;
        }
        compare_window(2, 32, 36);
    }
    /* The pivot samples and all eleven variable pairs share a low
       dword. C chooses the upper pivot and Blade the lower one. Tie
       either pivot on both sides, or exchange the two pivot values. */
    for (unsigned word = 0; word < 177147; ++word) {
        uint64_t *a = data + 3;
        uint64_t lo = split - carry, hi = split + carry;
        data[0] = data[35] = split;
        data[1] = data[36] = UINT64_MAX;
        data[2] = data[34] = 0;
        a[0] = a[30] = hi;
        a[8] = a[22] = lo;
        a[15] = split;
        a[13] = lo - 1;
        a[17] = hi + 1;
        a[14] = hi - 1;
        a[16] = lo + 1;
        unsigned digits = word;
        for (unsigned j = 1; j <= 12; ++j) {
            if (j == 8) continue;
            unsigned side = digits % 3;
            a[j] = side == 0 ? lo : hi;
            a[30 - j] = side == 1 ? hi : lo;
            digits /= 3;
        }
        compare_window(3, 31, 37);
    }
    /* Blade samples three zeros and C samples two maxima. Even
       after removing zeros and UINT64_MAX - 1, at least 19 maxima
       remain, enough for another partition in Blade. */
    for (unsigned word = 0; word < 177147; ++word) {
        uint64_t *a = data + 4;
        data[0] = data[37] = 0;
        data[1] = data[38] = UINT64_MAX;
        data[2] = split;
        data[3] = split - 1;
        for (unsigned i = 0; i < 33; ++i) a[i] = UINT64_MAX;
        a[8] = a[16] = a[24] = 0;
        unsigned digits = word;
        for (unsigned j = 0; j < 11; ++j) {
            unsigned digit = digits % 3;
            a[2 * j + 1] = digit ? UINT64_MAX - (digit - 1) : 0;
            digits /= 3;
        }
        compare_window(4, 33, 39);
    }
    /* The three quarter samples lie just below the sign bit. The C
       pivot uses the ends instead, where both keys are above it. */
    for (unsigned word = 0; word < 177147; ++word) {
        uint64_t *a = data + 3;
        data[0] = data[37] = UINT64_MAX;
        data[1] = data[38] = 0;
        data[2] = data[39] = split;
        for (unsigned i = 0; i < 34; ++i) a[i] = split;
        a[0] = a[33] = split + 1;
        a[9] = a[17] = a[25] = split - 1;
        unsigned digits = word;
        for (unsigned j = 0; j < 11; ++j) {
            a[2 * j + 2] = split - 1 + digits % 3;
            digits /= 3;
        }
        compare_window(3, 34, 40);
    }
    /* Each mirrored pair straddles the sign boundary. Blade samples
       one such pair and the center key, so the first partition leaves
       17 and 18 keys, both above the insertion limit. */
    for (unsigned word = 0; word < 177147; ++word) {
        uint64_t *a = data + 5;
        for (unsigned i = 0; i < 5; ++i) data[i] = UINT64_MAX - i;
        for (unsigned i = 0; i < 3; ++i) data[40 + i] = i;
        unsigned digits = word;
        for (unsigned j = 0; j < 17; ++j) {
            unsigned digit = digits % 3;
            a[j] = digit == 0 ? split - 1 : digit == 1 ? split : 0;
            a[34 - j] = ~a[j];
            digits /= 3;
        }
        a[17] = split;
        compare_window(5, 35, 43);
    }
    /* Keep the histogram fixed across every ternary word. Rotate
       each triple independently, moving equal keys between sampling
       positions while keeping six guard words on each side. */
    for (unsigned word = 0; word < 177147; ++word) {
        for (unsigned i = 0; i < 6; ++i) {
            data[i] = UINT64_MAX - i;
            data[39 + i] = i;
        }
        unsigned digits = word;
        for (unsigned j = 0; j < 11; ++j) {
            for (unsigned k = 0; k < 3; ++k)
                data[6 + 3 * j + k] = split - 1 + (digits + k) % 3;
            digits /= 3;
        }
        compare_window(6, 33, 45);
    }
    /* Mirror a ternary word about a run equal to the sign boundary.
       Each opposing pair has equal low words but a different high word
       unless both keys belong to the middle run. */
    for (unsigned word = 0; word < 177147; ++word) {
        for (unsigned i = 0; i < 7; ++i) {
            data[i] = UINT64_MAX - i;
            data[40 + i] = i;
        }
        unsigned digits = word;
        for (unsigned j = 0; j < 11; ++j) {
            uint64_t delta = (uint64_t)(digits % 3) << 32;
            data[7 + j] = split - delta;
            data[18 + j] = split;
            data[39 - j] = split + delta;
            digits /= 3;
        }
        compare_window(7, 33, 47);
    }
    /* Straddle a 32-bit carry with triples sharing the same middle
       value. Rotate each triple to change which sample the pivot sees
       without changing the multiset of values in the window. */
    for (unsigned word = 0; word < 177147; ++word) {
        for (unsigned i = 0; i < 8; ++i) {
            data[i] = UINT64_MAX - i;
            data[41 + i] = i;
        }
        unsigned digits = word;
        for (unsigned j = 0; j < 11; ++j) {
            unsigned turn = digits % 3;
            uint64_t *p = data + 8 + 3 * j;
            p[turn] = split - j - 1;
            p[(turn + 1) % 3] = split;
            p[(turn + 2) % 3] = split + j + 1;
            digits /= 3;
        }
        compare_window(8, 33, 49);
    }
    /* Mirror eleven ternary choices around the sign bit. Each pair
       either adds two equal pivots or straddles them by whole high words. */
    for (unsigned word = 0; word < 177147; ++word) {
        for (unsigned i = 0; i < 9; ++i) data[i] = UINT64_MAX - i;
        for (unsigned i = 32; i < 39; ++i) data[i] = i;
        unsigned digits = word;
        data[20] = split;
        for (unsigned j = 0; j < 11; ++j) {
            unsigned turn = digits % 3;
            uint64_t step = (uint64_t)(1 + j) << 32;
            data[9 + j] = split - step + step * turn;
            data[31 - j] = split + step - step * turn;
            digits /= 3;
        }
        compare_window(9, 23, 39);
    }
    finish_cases();
}
