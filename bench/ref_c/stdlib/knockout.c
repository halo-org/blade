#include "knockout.h"
#include "deal.h"

uint64_t knockout_sample(uint64_t h, unsigned seed, unsigned n, unsigned reach) {
    unsigned cards[32], field[32], lost[32] = {0}, wins = 0;
    h = deal(h, cards, seed, n, reach);
    for (unsigned i = 0; i < n; ++i)
        field[i] = i;
    unsigned size = n;
    for (unsigned round = 1; size > 1; ++round) {
        unsigned count = 0;
        for (unsigned i = 0; i + 1 < size; i += 2) {
            unsigned a = field[i], b = field[i+1];
            unsigned winner = cards[a] > cards[b] ? a : b;
            lost[winner == a ? b : a] = round;
            field[count++] = winner;
            wins += cards[winner] == n - 1;
        }
        if (size % 2) field[count++] = field[size-1];
        size = count;
    }
    for (unsigned i = 0; i < n; ++i)
        h = fold(h, lost[i]);
    return fold(h, wins);
}
