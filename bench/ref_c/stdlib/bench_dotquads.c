#define _POSIX_C_SOURCE 200809L
#include "dotquads.h"
#include "../timer.h"

static uint64_t dotquads(unsigned slot, unsigned bits) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 128; ++i)
        h = dotquads_sample(h, i, slot, bits);
    return h;
}

void bench_dotquads(void) {
    uint64_t start;
    start = now_ns();
    measure("quad-0-mask-0", 128, start, dotquads(0, 0), 0x3700ed5e360d547b);
    start = now_ns();
    measure("quad-0-mask-9", 128, start, dotquads(0, 9), 0x58d1308373765f9f);
    start = now_ns();
    measure("quad-0-mask-23", 128, start, dotquads(0, 23), 0x78196375e93c96c7);
    start = now_ns();
    measure("quad-0-mask-32", 128, start, dotquads(0, 32), 0x37e8fb59af57d0a7);
    start = now_ns();
    measure("quad-1-mask-0", 128, start, dotquads(1, 0), 0x7e6deda7a2a6b683);
    start = now_ns();
    measure("quad-1-mask-9", 128, start, dotquads(1, 9), 0x22333b90bb9eef53);
    start = now_ns();
    measure("quad-1-mask-23", 128, start, dotquads(1, 23), 0x8375e014dd364933);
    start = now_ns();
    measure("quad-1-mask-32", 128, start, dotquads(1, 32), 0xf4aae33096722d5b);
    start = now_ns();
    measure("quad-2-mask-0", 128, start, dotquads(2, 0), 0x648da0a195374f3e);
    start = now_ns();
    measure("quad-2-mask-9", 128, start, dotquads(2, 9), 0xdc884475e1dbe976);
    start = now_ns();
    measure("quad-2-mask-23", 128, start, dotquads(2, 23), 0x7822f16697f3fade);
    start = now_ns();
    measure("quad-2-mask-32", 128, start, dotquads(2, 32), 0xdce4f06c93c2a3de);
    start = now_ns();
    measure("quad-3-mask-0", 128, start, dotquads(3, 0), 0xd8a8cf65ba53ee4f);
    start = now_ns();
    measure("quad-3-mask-9", 128, start, dotquads(3, 9), 0xc344e09773a97e63);
    start = now_ns();
    measure("quad-3-mask-23", 128, start, dotquads(3, 23), 0x821f213fcdec433b);
    start = now_ns();
    measure("quad-3-mask-32", 128, start, dotquads(3, 32), 0xa4e66923e6126417);
}
