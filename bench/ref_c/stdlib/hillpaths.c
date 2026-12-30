#include "hillpaths.h"

typedef struct { unsigned height, length; uint64_t ways; } Cell;

/* Strict ascent bounds recursion by the number of distinct heights. */
static void climb(Cell *grid, int n, int i) {
    Cell *start = grid + i;
    if (start->length) return;
    start->length = 1;
    start->ways = 1;
    const int dx[] = {0, 1, 0, -1}, dy[] = {-1, 0, 1, 0};
    for (unsigned k = 0; k < 4; ++k) {
        int x = i%n + dx[k], y = i/n + dy[k];
        if (x < 0 || x >= n || y < 0 || y >= n) continue;
        Cell *next = grid + y*n + x;
        if (next->height <= start->height) continue;
        climb(grid, n, y*n + x);
        if (start->length <= next->length) {
            start->length = next->length + 1;
            start->ways = next->ways;
        } else if (start->length == next->length + 1) {
            start->ways += next->ways;
        }
    }
}

uint64_t hillpaths_sample(uint64_t h, unsigned seed, unsigned n, unsigned levels) {
    check(seed < 64 && n && n <= 8 && levels && levels <= 32, "climb limits");
    Cell grid[64] = {0};
    for (unsigned i = 0; i < n*n; ++i) {
        grid[i].height = (19*seed + 11*i + ((i+3)*(i+7)*(seed+5))%101)%levels;
        h = fold(h, grid[i].height);
    }
    for (unsigned i = 0; i < n*n; ++i) {
        climb(grid, (int)n, (int)i);
        h = fold(fold(h, grid[i].length), grid[i].ways);
    }
    return h;
}
