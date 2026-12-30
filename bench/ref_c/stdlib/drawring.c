#include "drawring.h"
#include "deal.h"

uint64_t drawring_sample(uint64_t h, unsigned seed, unsigned n, unsigned reach) {
    unsigned cards[32], next[32], prev[32], total = 0;
    h = deal(h, cards, seed, n, reach);
    for (unsigned i = 0; i < n; ++i) {
        unsigned a = cards[i], b = cards[(i+1)%n];
        next[a] = b;
        prev[b] = a;
    }
    unsigned head = cards[0];
    for (unsigned rank = 0; rank < n; ++rank) {
        /* Search both ways. A tie goes to forward rotation. */
        unsigned left = head, right = head, distance = 0;
        while (left != rank && right != rank) {
            left = prev[left];
            right = next[right];
            ++distance;
        }
        h = fold(h, 2*distance + (right != rank));
        total += distance;
        head = next[rank];
        next[prev[rank]] = head;
        prev[head] = prev[rank];
    }
    return fold(h, total);
}
