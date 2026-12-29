#include "credits.h"

/* Compute the candidate sum in 64 bits. An overflow leaves both
   balances unchanged. A zero increment never reaches accounting. */
uint64_t credits_sample(uint64_t h, unsigned seed, uint64_t amount, uint64_t mode) {
    unsigned stream = (mode & 1) ? 3 : 0;
    uint64_t raw = amount | ((mode >> 1) << 31);
    unsigned cut = seed % 13;
    h = fold(fold(h, cut), 13-cut);
    h = fold(fold(h, stream), amount);
    for (unsigned i = 0; i < 4; ++i) h = fold(h, (raw >> (24-i*8)) & 255);
    int64_t connection = 0, credit = 0;
    unsigned status = 1;
    if (amount) {
        int64_t prior = INT32_MAX - (int64_t)amount + (int64_t)(seed%3) - 1;
        int64_t sum = prior + (int64_t)amount;
        status = sum > INT32_MAX ? 3 : 0;
        int64_t result = status ? prior : sum;
        connection = stream ? seed : result;
        credit = stream ? result : seed;
    }
    h = fold(fold(h, amount ? 18 : 1), status);
    h = fold(fold(h, (uint64_t)connection), (uint64_t)credit);
    return fold(h, status && stream);
}
