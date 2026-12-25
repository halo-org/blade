#include "internal.h"

/* Explore alternative loop-entry offsets and duplicate live-in copies.
 * Backward targets, jump destinations and actual current pc are enough
 * for most rotated, nested and multi-latch loops. These are hints, not
 * assumptions about instruction boundaries or reachable control flow. */
enum { CHOICES = 128, TARGETS = 64, RETRIES = 512 };
typedef struct {
    TvCode code;
    unsigned used, which[CHOICES], count[CHOICES];
} Search;

static unsigned pick(void *state, size_t from, const uint16_t *loc, unsigned n, uint16_t v) {
    Search *s = state;
    unsigned choices[TARGETS], total = 0;
    if (loc) {
        for (unsigned j = n; j > 16; --j)
            if (loc[j-1] == v) choices[total++] = j-1;
        /* Prefer callee-saved copies to transient argument registers. */
        static const unsigned order[] = {3,5,12,13,14,15,0,8,9,10,11,1,6,7,2};
        for (unsigned j = 0; j < sizeof order/sizeof *order; ++j)
            if (loc[order[j]] == v) choices[total++] = order[j];
    } else {
        const uint8_t *p = s->code.bytes;
        for (size_t pc = 0; pc+1 < s->code.count && total+1 < TARGETS; ++pc) {
            size_t i = pc+1;
            unsigned op = p[pc], bytes;
            if (op == 0xeb || op >> 4 == 7) bytes = 1;
            else if (op == 0xe9) bytes = 4;
            else if (op == 15 && p[i++] >> 4 == 8) bytes = 4;
            else continue;
            if (i + bytes > s->code.count) continue;
            unsigned d = 0;
            for (unsigned k = 0; k < bytes; ++k) d |= (unsigned)p[i++] << (8*k);
            unsigned sign = 1u << (8*bytes-1);
            unsigned target = (unsigned)i + ((d^sign)-sign);
            if (target >= s->code.count || (target > pc && op != 0xeb && op != 0xe9)) continue;
            unsigned k = 0;
            while (k < total && choices[k] < target) ++k;
            if (k < total && choices[k] == target) continue;
            for (unsigned j = total++; j > k; --j) choices[j] = choices[j-1];
            choices[k] = target;
        }
        choices[total++] = (unsigned)from;
    }
    if (!total) return UINT16_MAX;
    if (total == 1) return choices[0];
    if (s->used == CHOICES) return UINT16_MAX;
    unsigned i = s->used++;
    s->count[i] = total;
    return s->which[i] < total ? choices[s->which[i]] : UINT16_MAX;
}

const char *tv_prove(TvMir mir, TvCode code, TvCert *out) {
    if (!out) return "missing output";
    out->size = 0;
    Search search = {.code = code};
    for (unsigned attempt = 0; attempt < RETRIES; ++attempt) {
        const char *why = tv_walk(mir,code,NULL,out,pick,&search,8*TV_SLOTS);
        if (!why) return NULL;
        while (search.used && ++search.which[search.used-1] >= search.count[search.used-1])
            search.which[--search.used] = 0;
        if (!search.used) return why;
        search.used = 0;
    }
    return "search budget";
}
