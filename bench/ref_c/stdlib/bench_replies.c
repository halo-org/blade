#define _POSIX_C_SOURCE 200809L
#include "replies.h"
#include "../timer.h"

static uint64_t replies(unsigned first, const char *reason, size_t limit, int chunked) {
    uint8_t body[128], out[258];
    for (size_t j = 0; j < sizeof body; ++j) body[j] = j*53;
    uint64_t h = 1;
    size_t len = strlen(reason);
    for (unsigned i = 0; i < 2048; ++i) {
        memset(out, 165, sizeof out);
        size_t width = (i/4)%(len+1), n = i%(limit+1), space = (i*37)%257;
        size_t used = put_reply(out+1, space, first+i%4, reason, width, body, n, chunked);
        h = fold(h, used);
        for (size_t j = 0; j < sizeof out; ++j) h = fold(h, out[j]);
    }
    return h;
}

void bench_replies(void) {
    uint64_t start;
    start = now_ns();
    measure("http-reply-empty", 2048, start, replies(200, "OK", 0, 0), 0xb224cb92c71a57b5);
    start = now_ns();
    measure("http-reply-zero-chunk", 2048, start, replies(200, "OK", 0, 1), 0x26bd458ceb862e69);
    start = now_ns();
    measure("http-reply-empty-reason", 2048, start, replies(400, "", 31, 0), 0xafe49055094186e1);
    start = now_ns();
    measure("http-reply-first", 2048, start, replies(198, "Early", 12, 0), 0x8f2b65a255175ff5);
    start = now_ns();
    measure("http-reply-no-content", 2048, start, replies(202, "Updated", 17, 1), 0x1d504fcf0d7fc7c8);
    start = now_ns();
    measure("http-reply-not-modified", 2048, start, replies(302, "Found", 19, 0), 0xbfae87148c19c2bc);
    start = now_ns();
    measure("http-reply-last", 2048, start, replies(598, "Custom", 23, 1), 0x4d41b4d5355120ef);
    start = now_ns();
    measure("http-reply-bad-reason", 2048, start,
            replies(500, "Fault\nRetry", 64, 0), 0x32d82cec44e17c54);
    start = now_ns();
    measure("http-reply-tilde", 2048, start, replies(300, " ~~~ ", 39, 1), 0xdaf1b4709895bffc);
    start = now_ns();
    measure("http-reply-length-nine", 2048, start, replies(200, "Ready", 9, 0), 0xcd67ea078b69648e);
    start = now_ns();
    measure("http-reply-length-ten", 2048, start, replies(200, "Ready", 10, 0), 0x13432e2d40436e42);
    start = now_ns();
    measure("http-reply-length-wide", 2048, start,
            replies(400, "File Not Found", 128, 0), 0x7617d9b873c859fe);
    start = now_ns();
    measure("http-reply-chunk-digit", 2048, start, replies(200, "Ready", 9, 1), 0xad9fae88d436be0);
    start = now_ns();
    measure("http-reply-chunk-hex", 2048, start, replies(200, "Ready", 15, 1), 0x21533038b1cb265c);
    start = now_ns();
    measure("http-reply-chunk-word", 2048, start, replies(200, "Ready", 16, 1), 0x752b29bf62ec2c74);
    start = now_ns();
    measure("http-reply-chunk-wide", 2048, start,
            replies(500, "Internal Error", 128, 1), 0xfcfc3c1f890c8ae0);
}
