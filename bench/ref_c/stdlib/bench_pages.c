#define _POSIX_C_SOURCE 200809L
#include "collections.h"
#include "../timer.h"

/* Reserve a subset of the pool, then queue work with its assigned page.
   Pop before allocating so the next arrival can reuse a completed page. */
static uint64_t page_queue(uint64_t reserved, unsigned period, unsigned burst) {
    uint64_t h = 1;
    for (unsigned run = 0; run < 128; ++run) {
        struct word_ring q = {0};
        uint64_t busy = 0;
        for (unsigned p = 0; p < 64; ++p)
            check(slab_alloc(&busy) == p, "initial allocation");
        for (unsigned p = 0; p < 64; ++p)
            if (!(reserved & (UINT64_C(1) << p)))
                check(slab_free(&busy, p), "initial release");
        for (unsigned t = 0; t < 192; ++t) {
            if ((run + t) % period == 0) {
                for (unsigned j = 0; j < burst; ++j) {
                    uint64_t task;
                    int ok = word_pop(&q, &task);
                    h = fold(h, ok);
                    if (ok) {
                        check(slab_free(&busy, task % 64), "completion");
                        h = fold(h, task);
                    }
                }
            }
            unsigned page = slab_alloc(&busy);
            h = fold(h, page);
            if (page < 64)
                check(word_push(&q, ((uint64_t)run << 32) + 64*t + page), "enqueue");
            h = fold(fold(h, busy), q.size);
            if (q.size) h = fold(h, word_at(&q, (run + 11*t) % q.size));
        }
        while (q.size) {
            uint64_t task;
            check(word_pop(&q, &task), "drain");
            check(slab_free(&busy, task % 64), "drain release");
            h = fold(h, task);
        }
        check(busy == reserved, "page leak");
    }
    return h;
}

void bench_pages(void) {
    uint64_t start;
    start = now_ns();
    measure("page-single", 128, start, page_queue(0x0, 1, 1), 0xcb040eef22f12001);
    start = now_ns();
    measure("page-blocked", 128, start, page_queue(0xffffffffffffffff, 1, 1), 0x673de58356690001);
    start = now_ns();
    measure("page-last", 128, start, page_queue(0x7fffffffffffffff, 2, 1), 0x198503cbbd4d9941);
    start = now_ns();
    measure("page-first", 128, start, page_queue(0xfffffffffffffffe, 2, 1), 0xd9ee6f1cdcd774c1);
    start = now_ns();
    measure("page-middle", 128, start, page_queue(0xfffffffeffffffff, 2, 1), 0xd366093eedda84c1);
    start = now_ns();
    measure("page-edges", 128, start, page_queue(0x7ffffffffffffffe, 3, 2), 0x460eb3e175d02025);
    start = now_ns();
    measure("page-striped", 128, start, page_queue(0x5555555555555555, 3, 2), 0x6b2b454d612795ea);
    start = now_ns();
    measure("page-quadrants", 128, start, page_queue(0x0000ffff0000ffff, 3, 2), 0x2994f4823c844eab);
    start = now_ns();
    measure("page-bands", 128, start, page_queue(0xff00ff00ff00ff00, 3, 2), 0x1f201f05e35a5719);
    start = now_ns();
    measure("page-saturation", 128, start, page_queue(0x0, 2, 1), 0x5495d99e43d82f1b);
    start = now_ns();
    measure("page-deficit", 128, start, page_queue(0x0, 5, 4), 0xaaa8c2ebc690e575);
    start = now_ns();
    measure("page-wrap", 128, start, page_queue(0x0, 7, 7), 0x29c36989ff2cbeda);
    start = now_ns();
    measure("page-burst", 128, start, page_queue(0x0, 16, 16), 0xf5dc9d1deb612c29);
    start = now_ns();
    measure("page-overdrain", 128, start, page_queue(0x0, 5, 8), 0x7565a068bafa808a);
}
