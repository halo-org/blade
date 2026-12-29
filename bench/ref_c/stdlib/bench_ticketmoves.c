#define _POSIX_C_SOURCE 200809L
#include "ticketmoves.h"
#include "../timer.h"

static uint64_t ticketmoves(unsigned n, unsigned kinds) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 128; ++i)
        h = ticketmoves_sample(h, i, n, kinds);
    return h;
}

void bench_ticketmoves(void) {
    uint64_t start;
    start = now_ns();
    measure("tickets-7-kinds-1", 128, start, ticketmoves(7, 1), 0x4ec9563180115001);
    start = now_ns();
    measure("tickets-7-kinds-2", 128, start, ticketmoves(7, 2), 0x38028eaeea6f9b01);
    start = now_ns();
    measure("tickets-7-kinds-7", 128, start, ticketmoves(7, 7), 0xf44a7cb548af739d);
    start = now_ns();
    measure("tickets-7-kinds-37", 128, start, ticketmoves(7, 37), 0x9ecf6c0129699df6);
    start = now_ns();
    measure("tickets-16-kinds-1", 128, start, ticketmoves(16, 1), 0xa0f748125dd38401);
    start = now_ns();
    measure("tickets-16-kinds-2", 128, start, ticketmoves(16, 2), 0x519594474b20ae01);
    start = now_ns();
    measure("tickets-16-kinds-7", 128, start, ticketmoves(16, 7), 0x83472646f97370a5);
    start = now_ns();
    measure("tickets-16-kinds-37", 128, start, ticketmoves(16, 37), 0x38b84f8e258a0b5d);
    start = now_ns();
    measure("tickets-33-kinds-1", 128, start, ticketmoves(33, 1), 0x345135982205e801);
    start = now_ns();
    measure("tickets-33-kinds-2", 128, start, ticketmoves(33, 2), 0x9c20316dc54bed81);
    start = now_ns();
    measure("tickets-33-kinds-7", 128, start, ticketmoves(33, 7), 0x3ebea6e136976957);
    start = now_ns();
    measure("tickets-33-kinds-37", 128, start, ticketmoves(33, 37), 0x37d7cbf8eea20116);
    start = now_ns();
    measure("tickets-64-kinds-1", 128, start, ticketmoves(64, 1), 0x8b0851de03450401);
    start = now_ns();
    measure("tickets-64-kinds-2", 128, start, ticketmoves(64, 2), 0x8b2eaa3fbecba601);
    start = now_ns();
    measure("tickets-64-kinds-7", 128, start, ticketmoves(64, 7), 0xd47de87b6c568e5f);
    start = now_ns();
    measure("tickets-64-kinds-37", 128, start, ticketmoves(64, 37), 0x7c4012e8334794ac);
}
