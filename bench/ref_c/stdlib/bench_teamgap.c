#define _POSIX_C_SOURCE 200809L
#include "teamgap.h"
#include "../timer.h"

static uint64_t teamgap(unsigned n, unsigned members) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = teamgap_sample(h, i, n, members);
    return h;
}

void bench_teamgap(void) {
    uint64_t start;
    start = now_ns();
    measure("teamgap-9-members-2", 64, start, teamgap(9, 2), 0xd6609c9255a7f6a1);
    start = now_ns();
    measure("teamgap-9-members-4", 64, start, teamgap(9, 4), 0xbaf5b5f0bcdde770);
    start = now_ns();
    measure("teamgap-9-members-7", 64, start, teamgap(9, 7), 0xb7d6fcdb9f3eaac3);
    start = now_ns();
    measure("teamgap-9-members-9", 64, start, teamgap(9, 9), 0xa290c6c38d4a78ae);
    start = now_ns();
    measure("teamgap-19-members-2", 64, start, teamgap(19, 2), 0x3dd73613b44c1a2f);
    start = now_ns();
    measure("teamgap-19-members-4", 64, start, teamgap(19, 4), 0x2482266b1e250e1f);
    start = now_ns();
    measure("teamgap-19-members-7", 64, start, teamgap(19, 7), 0xa2df5334d2840bfb);
    start = now_ns();
    measure("teamgap-19-members-9", 64, start, teamgap(19, 9), 0xeb73647b99c5fe2d);
    start = now_ns();
    measure("teamgap-33-members-2", 64, start, teamgap(33, 2), 0xfadada6898bc7b69);
    start = now_ns();
    measure("teamgap-33-members-4", 64, start, teamgap(33, 4), 0x94aafb19fc72c727);
    start = now_ns();
    measure("teamgap-33-members-7", 64, start, teamgap(33, 7), 0x9eecab2228ec7968);
    start = now_ns();
    measure("teamgap-33-members-9", 64, start, teamgap(33, 9), 0x8367d49f75de7c1e);
    start = now_ns();
    measure("teamgap-64-members-2", 64, start, teamgap(64, 2), 0x4a4b7fc4971a381b);
    start = now_ns();
    measure("teamgap-64-members-4", 64, start, teamgap(64, 4), 0x1bcccb21f980fe84);
    start = now_ns();
    measure("teamgap-64-members-7", 64, start, teamgap(64, 7), 0x9635571a55d3d749);
    start = now_ns();
    measure("teamgap-64-members-9", 64, start, teamgap(64, 9), 0xf32b760fbde129cb);
}
