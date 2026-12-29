#define _POSIX_C_SOURCE 200809L
#include "readings.h"
#include "../timer.h"

static uint64_t readings(const char *data, size_t width) {
    uint64_t h = 1;
    size_t len = strlen(data);
    for (unsigned i = 0; i < 1024; ++i)
        h = read_fields(h, (const uint8_t *)data, i%(len+1), width);
    return h;
}

void bench_readings(void) {
    uint64_t start;
    start = now_ns();
    measure("field-read-single", 1024, start, readings("1;12;123;1234;", 1), 0x77a1b5fc86829d51);
    start = now_ns();
    measure("field-read-short", 1024, start, readings("1;12;123;1234;", 3), 0xdea06933f5889cc9);
    start = now_ns();
    measure("field-read-delimiter", 1024, start, readings(";1;;2;3;;;4;", 2), 0xb364cefc4c889079);
    start = now_ns();
    measure("field-read-zero", 1024, start, readings("-0;0;00;0000;0x0;", 4), 0x7f14fbea1221d843);
    start = now_ns();
    measure("field-read-signs", 1024, start, readings("-;+;-7;+8;9;", 1), 0xc907647c549549c6);
    start = now_ns();
    measure("field-read-hex", 1024, start, readings("beef;ABcd;f00d;", 2), 0xd610bedde1d3e201);
    start = now_ns();
    measure("field-read-trailing", 1024, start, readings("42;765;98", 3), 0x5c1d9e25168a3404);
    start = now_ns();
    measure("field-read-space", 1024, start, readings(" 2;3 ; 4 ;5;", 3), 0x37f3098ea00ff5a9);
    start = now_ns();
    measure("field-read-limit", 1024, start, readings("18446744073709551615;", 7), 0x40557de0f8e9807d);
    start = now_ns();
    measure("field-read-overflow", 1024, start, readings("18446744073709551616;", 20), 0x21a634d79a6c6e2a);
    start = now_ns();
    measure("field-read-min", 1024, start, readings("-9223372036854775808;", 5), 0xeeb3273be46cd481);
    start = now_ns();
    measure("field-read-underflow", 1024, start, readings("-9223372036854775809;", 4), 0xb523fe8e48ecb960);
    start = now_ns();
    measure("field-read-digits", 1024, start, readings("000000000000000000000;1;", 7), 0xb0e56223d48fcace);
    start = now_ns();
    measure("field-read-wide", 1024, start, readings("ffffffffffffffff;10000000000000000;", 16), 0x48dec6a09729027);
}
