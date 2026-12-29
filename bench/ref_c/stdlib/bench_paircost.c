#define _POSIX_C_SOURCE 200809L
#include "paircost.h"
#include "../timer.h"

static uint64_t paircost(unsigned n, unsigned sites) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = paircost_sample(h, i, n, sites);
    return h;
}

void bench_paircost(void) {
    uint64_t start;
    start = now_ns();
    measure("paircost-8-sites-3", 64, start, paircost(8, 3), 0x3facb6cf5ad10691);
    start = now_ns();
    measure("paircost-8-sites-11", 64, start, paircost(8, 11), 0x11824449a023ba37);
    start = now_ns();
    measure("paircost-8-sites-37", 64, start, paircost(8, 37), 0xbb89f3d522c1f973);
    start = now_ns();
    measure("paircost-8-sites-128", 64, start, paircost(8, 128), 0xc881610e40b4f9ed);
    start = now_ns();
    measure("paircost-17-sites-3", 64, start, paircost(17, 3), 0xcdcb5fd6844581e9);
    start = now_ns();
    measure("paircost-17-sites-11", 64, start, paircost(17, 11), 0x5d47a434b07fada5);
    start = now_ns();
    measure("paircost-17-sites-37", 64, start, paircost(17, 37), 0x442d1ea9031efc87);
    start = now_ns();
    measure("paircost-17-sites-128", 64, start, paircost(17, 128), 0x90fb02a4420af84f);
    start = now_ns();
    measure("paircost-33-sites-3", 64, start, paircost(33, 3), 0x89d59155fb171665);
    start = now_ns();
    measure("paircost-33-sites-11", 64, start, paircost(33, 11), 0xb7b510981c09490b);
    start = now_ns();
    measure("paircost-33-sites-37", 64, start, paircost(33, 37), 0xca174695998a915d);
    start = now_ns();
    measure("paircost-33-sites-128", 64, start, paircost(33, 128), 0x4f4e47412ddd19e7);
    start = now_ns();
    measure("paircost-64-sites-3", 64, start, paircost(64, 3), 0x61927afc80faa4e1);
    start = now_ns();
    measure("paircost-64-sites-11", 64, start, paircost(64, 11), 0x639efee338d61719);
    start = now_ns();
    measure("paircost-64-sites-37", 64, start, paircost(64, 37), 0x394d868cb61dac05);
    start = now_ns();
    measure("paircost-64-sites-128", 64, start, paircost(64, 128), 0x2246097c205efc91);
}
