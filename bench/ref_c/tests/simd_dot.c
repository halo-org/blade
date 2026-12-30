#include "../simd_dot.c"
#include "cases.h"
#include <float.h>
#include <math.h>

enum { prefix = 10000, middle = count / 2 - 64, suffix = 97 };
_Static_assert(sizeof(float) == 4, "f32 inputs");

static void exercise(float expected) {
    /* All inputs between these three windows remain zero. */
    feed(a, prefix * sizeof *a);
    feed(b, prefix * sizeof *b);
    feed(a + middle, 128 * sizeof *a);
    feed(b + middle, 128 * sizeof *b);
    feed(a + count - suffix, suffix * sizeof *a);
    feed(b + count - suffix, suffix * sizeof *b);
    run();
    check(!memcmp(&result, &expected, sizeof result), "ordered dot result bits");
    uint64_t bits = checksum();
    complete(&bits, sizeof bits);
}

int main(int argc, char **argv) {
    begin_cases(argc, argv);
    float expected = 0;
    for (int i = 0; i < prefix; ++i) {
        a[i] = (i % 17 - 8) * 0.25f;
        b[i] = (i % 11 - 5) * 0.5f;
        expected += a[i] * b[i];
    }
    a[count - 1] = 7.5f;
    b[count - 1] = -3;
    exercise(expected - 22.5f);

    /* The 32-lane sum cancels the large terms before adding one. A
       sequential sum rounds away the one and would return zero. */
    memset(a, 0, prefix * sizeof *a);
    a[count - 1] = 0;
    a[0] = 0x1p24f;
    a[1] = 1;
    a[lanes] = -0x1p24f;
    b[0] = b[1] = b[lanes] = 1;
    exercise(1);

    /* Dyadic products stay exact in any order, including the final lane. */
    uint64_t seed = 18;
    expected = 0;
    for (int i = 0; i < prefix + suffix; ++i) {
        int j = i < prefix ? i : count - suffix + i - prefix;
        a[j] = ((int)(random64(&seed) % 33) - 16) * 0.125f;
        b[j] = ((int)(random64(&seed) % 33) - 16) * 0.25f;
        expected += a[j] * b[j];
    }
    exercise(expected);
    /* Fixed-size kernel: vary the active suffix across SIMD groups and
       reduction lanes. Powers of two keep the reference order-independent. */
    memset(a, 0, prefix * sizeof *a);
    memset(b, 0, prefix * sizeof *b);
    const int widths[] = {0, 1, 7, 8, 9, 15, 16, 17, 31, 32, 33, 63, 64, 65, suffix};
    for (unsigned i = 0; i < sizeof widths / sizeof *widths; ++i) {
        expected = 0;
        for (int j = 1; j <= suffix; ++j) {
            a[count - j] = j <= widths[i] ? (float)j : 0;
            b[count - j] = j % 2 ? 0.125f : -0.25f;
            expected += a[count - j] * b[count - j];
        }
        exercise(expected);
    }
    memset(a + count - suffix, 0, suffix * sizeof *a);
    a[lanes - 1] = FLT_MAX;
    b[lanes - 1] = 1;
    exercise(FLT_MAX);
    b[lanes - 1] = 2;
    exercise(INFINITY);
    b[lanes - 1] = -2;
    exercise(-INFINITY);
    a[lanes - 1] = FLT_MIN;
    b[lanes - 1] = 0.5f;
    exercise(FLT_MIN / 2);
    /* Separate the final lane fold from the accumulation in each lane.
       The unit rounds away only if it comes between the two large terms.
       Straddle each pair of adjacent eight-lane vectors. */
    memset(a, 0, prefix * sizeof *a);
    for (int boundary = 8; boundary < lanes; boundary += 8) {
        int i = boundary - 2;
        b[i] = b[i + 1] = b[i + 2] = 1;
        a[i] = 0x1p24f;
        a[i + 1] = 1;
        a[i + 2] = -0x1p24f;
        exercise(0);
        a[i + 1] = -0x1p24f;
        a[i + 2] = 1;
        exercise(1);
        a[i] = a[i + 1] = a[i + 2] = 0;
    }
    /* The same lane reappears far from either end. Check which contribution
       rounds away without depending on fused multiply-add behavior. */
    const int offsets[] = {0, 7, 16, 31};
    for (unsigned i = 0; i < sizeof offsets / sizeof *offsets; ++i) {
        int first = offsets[i], center = middle + first, last = count - lanes + first;
        b[first] = b[center] = b[last] = 1;
        a[first] = 0x1p24f;
        a[center] = 1;
        a[last] = -0x1p24f;
        exercise(0);
        a[center] = -0x1p24f;
        a[last] = 1;
        exercise(1);
        a[first] = a[center] = a[last] = 0;
    }
    /* Ties on opposite sides of zero must round to the even significand.
       Adding the negative zero product to a +0 lane still yields +0. */
    a[middle + 63] = FLT_TRUE_MIN;
    b[middle + 63] = -0.5f;
    exercise(0);
    b[middle + 63] = 1.5f;
    exercise(2 * FLT_TRUE_MIN);
    b[middle + 63] = -1.5f;
    exercise(-2 * FLT_TRUE_MIN);
    /* Exactly 32 subnormal products reach the least normal value.
       Remove a single ulp from the last lane to fall just below it. */
    a[middle + 63] = 0;
    for (int sign = -1; sign <= 1; sign += 2) {
        for (int i = 0; i < lanes; ++i) {
            a[middle + i] = FLT_MIN / lanes;
            b[middle + i] = (float)sign;
        }
        exercise(sign * FLT_MIN);
        a[middle + lanes - 1] -= FLT_TRUE_MIN;
        exercise(sign * (FLT_MIN - FLT_TRUE_MIN));
    }
    /* A half-ulp added in the next window rounds down for an even low
       bit and up for an odd one. Check the negative mirrors as well. */
    memset(a + middle, 0, 128 * sizeof *a);
    for (int sign = -1; sign <= 1; sign += 2) {
        for (int lane = 7; lane <= 24; lane += 17) {
            b[lane] = b[middle + lane] = 1;
            a[middle + lane] = sign * 0x1p-24f;
            a[lane] = (float)sign;
            exercise((float)sign);
            a[lane] = sign * (1 + 0x1p-23f);
            exercise(sign * (1 + 0x1p-22f));
            a[lane] = a[middle + lane] = 0;
        }
    }
    /* Two opposite maximum finite contributions cancel in one lane.
       Only a tiny term that follows the cancellation can survive it. */
    for (int sign = -1; sign <= 1; sign += 2) {
        int last = count - 1;
        b[lanes - 1] = b[middle + lanes - 1] = b[last] = 1;
        a[lanes - 1] = sign * FLT_MAX;
        a[middle + lanes - 1] = -sign * FLT_MAX;
        a[last] = sign * FLT_TRUE_MIN;
        exercise(sign * FLT_TRUE_MIN);
        a[middle + lanes - 1] = sign * FLT_TRUE_MIN;
        a[last] = -sign * FLT_MAX;
        exercise(0);
    }
    /* In one lane both half-ulp terms round away. Move them together
       to the adjacent lane and they combine before the final fold. */
    a[lanes - 1] = a[middle + lanes - 1] = a[count - 1] = 0;
    for (int sign = -1; sign <= 1; sign += 2) {
        a[15] = (float)sign;
        b[15] = 1;
        for (int lane = 15; lane <= 16; ++lane) {
            int center = middle + lane, last = count - lanes + lane;
            a[center] = a[last] = sign * 0x1p-24f;
            b[center] = b[last] = 1;
            exercise(sign * (lane == 15 ? 1.0f : 1 + 0x1p-23f));
            a[center] = a[last] = 0;
        }
    }
    /* Products exactly halfway between adjacent floats. The first tie
       rounds up to the even bit and the second rounds down to it. */
    a[15] = 0;
    for (int sign = -1; sign <= 1; sign += 2) {
        b[middle + 31] = sign * 1.5f;
        a[middle + 31] = 1 + 0x1p-23f;
        exercise(sign * (1.5f + 0x1p-22f));
        a[middle + 31] = 1 + 3 * 0x1p-23f;
        exercise(sign * (1.5f + 0x1p-21f));
    }
    /* Half a subnormal ulp rounds to zero. Three halves round up to
       two ulps, while five halves round down to the same even result. */
    a[middle + 31] = 0;
    for (int sign = -1; sign <= 1; sign += 2) {
        b[count - lanes] = sign * 0.5f;
        a[count - lanes] = FLT_TRUE_MIN;
        exercise(0);
        a[count - lanes] = 3 * FLT_TRUE_MIN;
        exercise(sign * (2 * FLT_TRUE_MIN));
        a[count - lanes] = 5 * FLT_TRUE_MIN;
        exercise(sign * (2 * FLT_TRUE_MIN));
    }
    /* Above twice the smallest normal value the spacing is two
       subnormal units. Add one, two or three of these units in a
       second window and check the two ties on either side. */
    a[count - lanes] = 0;
    const int rounded[] = {0, 2, 4};
    for (int sign = -1; sign <= 1; sign += 2) {
        a[8] = sign * FLT_MIN;
        b[8] = 2;
        b[count - lanes + 8] = (float)sign;
        for (int i = 0; i < 3; ++i) {
            a[count - lanes + 8] = (i + 1) * FLT_TRUE_MIN;
            exercise(sign * (2 * FLT_MIN + rounded[i] * FLT_TRUE_MIN));
        }
    }
    /* The spacing just below 2^24 is half the spacing above it.
       A three-quarter adjustment survives only toward zero. Cancel
       the large contribution in the last window to expose the residue. */
    a[8] = a[count - lanes + 8] = 0;
    for (int sign = -1; sign <= 1; sign += 2) {
        b[16] = b[middle + 16] = b[count - lanes + 16] = 1;
        a[16] = sign * 0x1p24f;
        a[count - lanes + 16] = -a[16];
        a[middle + 16] = sign * 0.75f;
        exercise(0);
        a[middle + 16] = -sign * 0.75f;
        exercise((float)-sign);
    }
    /* Start from an odd mantissa. A tie on either side must move one
       ulp to its even neighbor. Subtract the original in the last window. */
    a[16] = a[middle + 16] = a[count - lanes + 16] = 0;
    b[31] = b[middle + 31] = b[count - 1] = 1;
    for (int sign = -1; sign <= 1; sign += 2) {
        a[31] = sign * (1 + 0x1p-23f);
        a[count - 1] = -a[31];
        for (int delta = -1; delta <= 1; delta += 2) {
            a[middle + 31] = delta * 0x1p-24f;
            exercise(delta * 0x1p-23f);
        }
    }
    /* Two normal inputs produce a subnormal product just below the
       smallest normal. Cancel it in the same lane or the adjacent one
       to leave a single subnormal unit after the final reduction. */
    a[31] = a[middle + 31] = a[count - 1] = 0;
    for (int sign = -1; sign <= 1; sign += 2) {
        a[7] = sign * FLT_MIN;
        b[7] = 1;
        for (int lane = 7; lane <= 8; ++lane) {
            a[middle + lane] = -sign * FLT_MIN;
            b[middle + lane] = 1 - 0x1p-23f;
            exercise(sign * FLT_TRUE_MIN);
            a[middle + lane] = 0;
        }
    }
    /* Subtract the two largest distinct finite magnitudes. The
       difference is exactly one ulp, halved if both inputs are scaled. */
    for (int sign = -1; sign <= 1; sign += 2) {
        a[7] = sign * FLT_MAX;
        a[middle + 7] = -sign * 0x1.fffffcp127f;
        b[7] = b[middle + 7] = 1;
        exercise(sign * 0x1p104f);
        b[7] = b[middle + 7] = 0.5f;
        exercise(sign * 0x1p103f);
    }
    /* Round subnormal products on either side of two units. Both
       halfway cases must select the same even significand. */
    a[7] = a[middle + 7] = 0;
    for (int sign = -1; sign <= 1; sign += 2) {
        a[12] = sign * FLT_MIN;
        b[12] = 0x1.8p-23f;
        exercise(sign * 2 * FLT_TRUE_MIN);
        b[12] = 0x1.4p-22f;
        exercise(sign * 2 * FLT_TRUE_MIN);
    }
    /* In lane order the first two terms cancel before a second
       maximum magnitude enters the sum. Combining alternate lanes
       first would instead overflow, even though the result is finite. */
    a[12] = 0;
    for (int sign = -1; sign <= 1; sign += 2) {
        for (int start = 0; start <= lanes - 4; start += lanes - 4) {
            for (int j = 0; j < 4; ++j) {
                a[start + j] = (j % 2 ? -sign : sign) * FLT_MAX;
                b[start + j] = j == 3 ? 0.5f : 1;
            }
            exercise(sign * (FLT_MAX * 0.5f));
            for (int j = 0; j < 4; ++j) a[start + j] = 0;
        }
    }
    /* Add a half-ulp to an even or odd mantissa and cancel the
       original in the same lane. A neighboring lane contributes one
       after that cancellation, not before it. */
    b[2] = b[middle + 2] = b[count - lanes + 2] = b[3] = 1;
    for (int sign = -1; sign <= 1; sign += 2) {
        a[middle + 2] = a[3] = (float)sign;
        for (int odd = 0; odd < 2; ++odd) {
            a[2] = sign * (0x1p24f + 2 * odd);
            a[count - lanes + 2] = -a[2];
            exercise((float)(sign * (1 + 2 * odd)));
        }
    }
    /* Step from the largest subnormal up to the smallest normal in
       one lane. Subtract the starting value there and retain one unit
       alongside a two-unit contribution from the opposite end. */
    a[2] = a[middle + 2] = a[count - lanes + 2] = a[3] = 0;
    for (int sign = -1; sign <= 1; sign += 2) {
        for (int i = 0; i < lanes; i += lanes - 1) {
            int other = lanes - 1 - i;
            b[i] = b[middle + i] = b[count - lanes + i] = b[other] = 1;
            a[i] = sign * (FLT_MIN - FLT_TRUE_MIN);
            a[middle + i] = sign * FLT_TRUE_MIN;
            a[count - lanes + i] = -a[i];
            a[other] = sign * 2 * FLT_TRUE_MIN;
            exercise(sign * 3 * FLT_TRUE_MIN);
            a[i] = a[middle + i] = a[count - lanes + i] = a[other] = 0;
        }
    }
    /* The spacing immediately below 1 is half the spacing above.
       Subtract either a half or a full step, then cancel the unit.
       A neighboring lane makes even the tie case nonzero. */
    for (int sign = -1; sign <= 1; sign += 2) {
        int i = lanes / 2 - 1;
        b[i] = b[middle + i] = b[count - lanes + i] = b[i + 1] = 1;
        a[i] = (float)sign;
        a[count - lanes + i] = -a[i];
        a[i + 1] = sign * 0x1p-23f;
        a[middle + i] = -sign * 0x1p-25f;
        exercise(sign * 0x1p-23f);
        a[middle + i] = -sign * 0x1p-24f;
        exercise(sign * 0x1p-24f);
    }
    /* The last three lanes perform a half-ulp addition followed by
       cancellation. An odd mantissa rounds up; an even one rounds
       down. Keep the small residual in lane zero until the fold. */
    memset(a, 0, prefix * sizeof *a);
    memset(a + middle, 0, 128 * sizeof *a);
    memset(a + count - suffix, 0, suffix * sizeof *a);
    b[0] = b[lanes - 3] = b[middle + lanes - 2] = b[count - 1] = 1;
    for (int sign = -1; sign <= 1; sign += 2) {
        a[0] = sign * 4.0f;
        a[middle + lanes - 2] = (float)sign;
        for (int odd = 0; odd < 2; ++odd) {
            a[lanes - 3] = sign * (0x1p24f + 2 * odd);
            a[count - 1] = -a[lanes - 3];
            exercise(sign * (4.0f + 2 * odd));
        }
    }
    /* Multiply by the predecessor of one. At FLT_MIN this is a tie
       rounding up, but two subnormal units above it the product sits
       just below a tie. Cancel FLT_MIN in the next lane to expose it. */
    memset(a, 0, prefix * sizeof *a);
    memset(a + middle, 0, 128 * sizeof *a);
    memset(a + count - suffix, 0, suffix * sizeof *a);
    b[middle] = 0x1.fffffep-1f;
    b[count - lanes + 1] = 1;
    for (int sign = -1; sign <= 1; sign += 2) {
        a[count - lanes + 1] = -sign * FLT_MIN;
        a[middle] = sign * FLT_MIN;
        exercise(0.0f);
        a[middle] = sign * (FLT_MIN + 2 * FLT_TRUE_MIN);
        exercise(sign * FLT_TRUE_MIN);
    }
    /* A half unit is exactly halfway between consecutive floats at
       2^23. Cancel the original value one lane later so the result
       distinguishes the two ties, including for negative inputs. */
    memset(a + middle, 0, 128 * sizeof *a);
    memset(a + count - suffix, 0, suffix * sizeof *a);
    b[4] = b[middle + 5] = b[count - lanes + 6] = 1;
    for (int sign = -1; sign <= 1; sign += 2) {
        for (int odd = 0; odd < 2; ++odd) {
            a[4] = sign * (0x1p23f + odd);
            a[middle + 5] = sign * 0.5f;
            a[count - lanes + 6] = -a[4];
            exercise(odd ? (float)sign : 0.0f);
        }
    }
    /* The product of 1+d and 1-d rounds to one. Cancel that rounded
       product in the same lane, then add the exact missing square
       in the last window. */
    memset(a, 0, prefix * sizeof *a);
    memset(a + middle, 0, 128 * sizeof *a);
    memset(a + count - suffix, 0, suffix * sizeof *a);
    b[middle + 7] = b[count - lanes + 7] = 1;
    for (int sign = -1; sign <= 1; sign += 2) {
        for (int i = 0; i < 2; ++i) {
            float delta = i ? 0x1p-23f : 0x1p-22f;
            a[7] = sign * (1 + delta);
            b[7] = 1 - delta;
            a[middle + 7] = (float)-sign;
            a[count - lanes + 7] = sign * delta * delta;
            exercise(sign * delta * delta);
        }
    }
    /* Half an ulp rounds to the even endpoint. Subtract the lower
       endpoint in the same lane to isolate the rounding decision. */
    for (int sign = -1; sign <= 1; sign += 2) {
        for (int odd = 0; odd < 2; ++odd) {
            float low = 1 + odd * 0x1p-23f;
            a[7] = sign * low;
            b[7] = 1;
            a[middle + 7] = sign * 0x1p-12f;
            b[middle + 7] = 0x1p-12f;
            a[count - lanes + 7] = -sign * low;
            exercise(odd ? sign * 0x1p-23f : 0.0f);
        }
    }
    /* The exact product is half or one and a half subnormal units
       below FLT_MIN. Round to even before subtracting the normal
       endpoint in the same lane. */
    a[count - lanes + 7] = 0;
    for (int sign = -1; sign <= 1; sign += 2) {
        a[7] = sign * FLT_MIN;
        a[middle + 7] = -sign * FLT_MIN;
        b[middle + 7] = 1;
        b[7] = 0x1.fffffep-1f;
        exercise(0.0f);
        b[7] = 0x1.fffffap-1f;
        exercise(-sign * 2 * FLT_TRUE_MIN);
    }
    /* Half a subnormal unit rounds to zero and three halves round
       to two. Add one more unit after the product has rounded. */
    for (int sign = -1; sign <= 1; sign += 2) {
        a[7] = sign * FLT_MIN;
        a[middle + 7] = sign * FLT_TRUE_MIN;
        b[7] = 0x1p-24f;
        exercise(sign * FLT_TRUE_MIN);
        b[7] = 0x1.8p-23f;
        exercise(sign * 3 * FLT_TRUE_MIN);
    }
    /* Just below one, the spacing is half that above one. Round a
       subtraction by half or three halves of this smaller spacing,
       then cancel the unit in the same lane. */
    for (int sign = -1; sign <= 1; sign += 2) {
        a[7] = sign;
        b[7] = 1;
        a[middle + 7] = -sign * 0x1p-12f;
        a[count - lanes + 7] = -sign;
        b[count - lanes + 7] = 1;
        b[middle + 7] = 0x1p-13f;
        exercise(0.0f);
        b[middle + 7] = 0x1.8p-12f;
        exercise(-sign * 0x1p-23f);
    }
    /* Add half an ulp twice in one lane. An even starting value
       absorbs both increments. An odd one keeps only the first.
       Cancel the starting value in the next reduction lane. */
    b[7] = b[middle + 7] = b[count - lanes + 7] = b[count - lanes + 8] = 1;
    for (int sign = -1; sign <= 1; sign += 2) {
        for (int odd = 0; odd < 2; ++odd) {
            a[7] = sign * (1 + odd * 0x1p-23f);
            a[middle + 7] = a[count - lanes + 7] = sign * 0x1p-24f;
            a[count - lanes + 8] = -a[7];
            exercise(odd ? sign * 0x1p-23f : 0.0f);
        }
    }
    /* Just above 2^25 the spacing is four. An increment of six
       rounds up or down depending on the low bit of the starting
       significand. Cancel the starting value one lane later. */
    for (int sign = -1; sign <= 1; sign += 2) {
        for (int odd = 0; odd < 2; ++odd) {
            a[7] = sign * (0x1p25f + 4 * odd);
            a[middle + 7] = sign * 6;
            a[count - lanes + 7] = 0;
            a[count - lanes + 8] = -a[7];
            exercise(sign * (odd ? 4.0f : 8.0f));
        }
    }
    /* Step back below 2^24 where the spacing is one, landing exactly
       between adjacent integers. Reduce the rounded value against the
       original in the following lane to expose the tie direction. */
    for (int sign = -1; sign <= 1; sign += 2) {
        for (int odd = 0; odd < 2; ++odd) {
            a[7] = sign * (0x1p24f - odd);
            a[middle + 7] = -sign * 2.5f;
            a[count - lanes + 8] = -a[7];
            exercise(-sign * (odd ? 3.0f : 2.0f));
        }
    }
    /* Just below one, subtract one and a half units of the last
       place. The even endpoint lies two units below one in both
       cases, so cancellation in the next lane leaves one or two. */
    for (int sign = -1; sign <= 1; sign += 2) {
        for (int odd = 0; odd < 2; ++odd) {
            a[7] = sign * (1.0f - odd * 0x1p-24f);
            a[middle + 7] = -sign * 0x1.8p-24f;
            a[count - lanes + 8] = -a[7];
            exercise(-sign * (odd ? 0x1p-24f : 0x1p-23f));
        }
    }
    /* Cross one from its predecessor. The spacing doubles, so the
       two exact sums land halfway above an even or an odd endpoint. */
    for (int sign = -1; sign <= 1; sign += 2) {
        for (int odd = 0; odd < 2; ++odd) {
            a[7] = sign * (1.0f - 0x1p-24f);
            a[middle + 7] = sign * (odd ? 0x1p-22f : 0x1p-23f);
            a[count - lanes + 8] = -sign;
            exercise(odd ? sign * 0x1p-22f : 0.0f);
        }
    }
    /* At a large exponent, add one and a half units in the last
       place. Both sums round to the same even endpoint. Cancel the
       starting value one lane later to recover the rounded increment. */
    for (int sign = -1; sign <= 1; sign += 2) {
        for (int odd = 0; odd < 2; ++odd) {
            a[7] = sign * (0x1p120f + odd * 0x1p97f);
            a[middle + 7] = sign * 0x1.8p97f;
            a[count - lanes + 8] = -a[7];
            exercise(sign * (odd ? 0x1p97f : 0x1p98f));
        }
    }
    /* Products with 1.5 land halfway between floats. Cancel 1.5 in
       a different lane to observe rounding to either even neighbor. */
    a[middle + 7] = 0;
    b[7] = 1.5f;
    for (int sign = -1; sign <= 1; sign += 2) {
        for (int i = 0; i < 2; ++i) {
            a[7] = sign * (1.0f + (2 * i + 1) * 0x1p-23f);
            a[count - lanes + 8] = -sign * 1.5f;
            exercise(sign * (i ? 0x1p-21f : 0x1p-22f));
        }
    }
    /* On either side of a halfway case, 1.25 times one or three
       units rounds to one or four units. Remove the leading 1.25. */
    b[7] = 1.25f;
    for (int sign = -1; sign <= 1; sign += 2) {
        for (int i = 0; i < 2; ++i) {
            a[7] = sign * (1.0f + (2 * i + 1) * 0x1p-23f);
            a[count - lanes + 8] = -sign * 1.25f;
            exercise(sign * (i ? 0x1p-21f : 0x1p-23f));
        }
    }
    /* Approach one from below, where the input spacing is half as
       large. At 1.75 the products lose 2.625 or 4.375 units, which
       round in opposite directions before cancellation. */
    b[7] = 1.75f;
    for (int sign = -1; sign <= 1; sign += 2) {
        for (int i = 0; i < 2; ++i) {
            a[7] = sign * (1.0f - (2 * i + 3) * 0x1p-24f);
            a[count - lanes + 8] = -sign * 1.75f;
            exercise(-sign * (i ? 0x1p-21f : 0x1.8p-22f));
        }
    }
    /* Around 2.5 a product increment of 2.5 or 7.5 units rounds to
       the even neighbor. Cancel the shared part in another lane. */
    b[7] = 1.25f;
    for (int sign = -1; sign <= 1; sign += 2) {
        for (int i = 0; i < 2; ++i) {
            a[7] = sign * (2.0f + (2 * i + 1) * 0x1p-21f);
            a[count - lanes + 8] = -sign * 2.5f;
            exercise(sign * (i ? 0x1p-19f : 0x1p-21f));
        }
    }
    /* Multiplying by 9/8 puts both products halfway between floats.
       After removing 4.5 the increments round to four and fourteen ulps. */
    b[7] = 1.125f;
    for (int sign = -1; sign <= 1; sign += 2) {
        for (int odd = 0; odd < 2; ++odd) {
            a[7] = sign * (4.0f + 8 * odd * 0x1p-21f + 0x1p-19f);
            a[count - lanes + 8] = -sign * 4.5f;
            exercise(sign * (odd ? 0x1.cp-18f : 0x1p-19f));
        }
    }
    finish_cases();
}
