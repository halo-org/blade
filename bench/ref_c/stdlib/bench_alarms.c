#define _POSIX_C_SOURCE 200809L
#include "alarms.h"
#include "../timer.h"

enum alarms_case { immediate, late, frozen, backward, saturate, huge, retract,
                   prune, fired, wide, burst, silent, cohort };

static uint64_t tick(uint64_t h, struct agenda *a, uint64_t now) {
    struct reminder next = agenda_first(a);
    struct reminder event = poll_due(a, now);
    h = fold(fold(h, next.ticket != 0), next.deadline);
    h = fold(fold(h, event.ticket != 0), event.tag);
    return fold(h, a->count);
}

static uint64_t alarms(enum alarms_case op) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 128; ++i) {
        struct virtual_time c = {0};
        struct agenda a = {0};
        uint64_t tickets[96];
        uint64_t base = i;
        if (op == saturate) base = UINT64_MAX-i;
        if (op == wide) base = UINT32_MAX-i;
        h = fold(h, jump_to(&c, base));
        for (unsigned j = 0; j < 96; ++j) {
            uint64_t delay = (i+17*j)%47;
            if (op == immediate || op == fired) delay = 0;
            if (op == huge) delay = UINT64_MAX-delay;
            if (op == burst) delay = 256;
            if (op == cohort) delay = 32-j%32;
            uint64_t tag = op == silent ? 0 : UINT64_MAX-i-j;
            tickets[j] = alarm_after(&a, &c, delay, tag);
            h = fold(h, tickets[j] != 0);
            if (op == retract && j%2) h = fold(h, agenda_cancel(&a, tickets[j]));
            if (op == prune && j >= 8) h = fold(h, agenda_cancel(&a, tickets[j-8]));
            if (op == backward) jump_to(&c, (i+31*j)%193);
            else if (op == burst && j == 70) elapse(&c, 256);
            else if (op == late) elapse(&c, 97);
            else elapse(&c, op == frozen ? 0 : 1);
            h = fold(h, c.tick);
            h = tick(h, &a, c.tick);
            if (op == fired) h = fold(h, agenda_cancel(&a, tickets[j]));
        }
        jump_to(&c, UINT64_MAX);
        for (unsigned j = 0; j < 65; ++j) h = tick(h, &a, c.tick);
    }
    return h;
}

void bench_alarms(void) {
    uint64_t start;
    start = now_ns();
    measure("alarm-immediate", 128, start, alarms(immediate), 0xc69ad0df59b52301);
    start = now_ns();
    measure("alarm-overdue", 128, start, alarms(late), 0x2ea1c64b5666b435);
    start = now_ns();
    measure("alarm-frozen", 128, start, alarms(frozen), 0xbc2c91870348391c);
    start = now_ns();
    measure("alarm-backward", 128, start, alarms(backward), 0xa92525c080e37a2f);
    start = now_ns();
    measure("alarm-saturated", 128, start, alarms(saturate), 0xd372f4d635fb0d0f);
    start = now_ns();
    measure("alarm-huge-delay", 128, start, alarms(huge), 0x198d6c0411d9f373);
    start = now_ns();
    measure("alarm-retract", 128, start, alarms(retract), 0x37fb01e4c7dc09be);
    start = now_ns();
    measure("alarm-prune", 128, start, alarms(prune), 0xc67aed8a2fa59805);
    start = now_ns();
    measure("alarm-after-fire", 128, start, alarms(fired), 0x93516d8c7727b001);
    start = now_ns();
    measure("alarm-cross-32", 128, start, alarms(wide), 0x959b96466504210e);
    start = now_ns();
    measure("alarm-backlog", 128, start, alarms(burst), 0x52fac6d792afef01);
    start = now_ns();
    measure("alarm-zero-tag", 128, start, alarms(silent), 0x79f0bafa36d2466);
    start = now_ns();
    measure("alarm-cohort", 128, start, alarms(cohort), 0xecab869adf56ba81);
}
