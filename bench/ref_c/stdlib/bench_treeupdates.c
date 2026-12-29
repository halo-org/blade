#define _POSIX_C_SOURCE 200809L
#include "treeupdates.h"
#include "../timer.h"

static uint64_t treeupdates(uint64_t x, uint64_t y) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 128; ++i) h = treeupdates_sample(h, i, x, y);
    return h;
}

void bench_treeupdates(void) {
    uint64_t start;
    start = now_ns();
    measure("update-15-edits-1", 128, start, treeupdates(15, 1), 0xde1f85e24e2b9ad3);
    start = now_ns();
    measure("update-15-edits-7", 128, start, treeupdates(15, 7), 0x03efd22f4d31be3e);
    start = now_ns();
    measure("update-15-edits-16", 128, start, treeupdates(15, 16), 0xce4546d8c6a4c4a7);
    start = now_ns();
    measure("update-15-edits-33", 128, start, treeupdates(15, 33), 0xe474ac22826b8933);
    start = now_ns();
    measure("update-17-edits-1", 128, start, treeupdates(17, 1), 0xba6c456807f3cded);
    start = now_ns();
    measure("update-17-edits-7", 128, start, treeupdates(17, 7), 0xa04b4442cf434e38);
    start = now_ns();
    measure("update-17-edits-16", 128, start, treeupdates(17, 16), 0x487edf5e9e2eff5e);
    start = now_ns();
    measure("update-17-edits-33", 128, start, treeupdates(17, 33), 0x363975912cb850ef);
    start = now_ns();
    measure("update-65-edits-1", 128, start, treeupdates(65, 1), 0x49b5eef1f0a52124);
    start = now_ns();
    measure("update-65-edits-7", 128, start, treeupdates(65, 7), 0xfa16e7ae29d04f45);
    start = now_ns();
    measure("update-65-edits-16", 128, start, treeupdates(65, 16), 0x14ca0a83d77bd794);
    start = now_ns();
    measure("update-65-edits-33", 128, start, treeupdates(65, 33), 0x652a49afa2fafe53);
    start = now_ns();
    measure("update-128-edits-1", 128, start, treeupdates(128, 1), 0x61f4f8fefddeb668);
    start = now_ns();
    measure("update-128-edits-7", 128, start, treeupdates(128, 7), 0x15978f231bf3760a);
    start = now_ns();
    measure("update-128-edits-16", 128, start, treeupdates(128, 16), 0x4ef10bfd94796279);
    start = now_ns();
    measure("update-128-edits-33", 128, start, treeupdates(128, 33), 0x8f3b246849993b60);
}
