#define _POSIX_C_SOURCE 200809L
#include "respout.h"
#include "../timer.h"

enum reply_case { signed_edges, lines, binary, nullable, map_set, empty, depth,
                  room, newline, truth, missing, negative, surplus };

static struct reply_atom atom(char tag, int64_t value) {
    return (struct reply_atom){tag, value, NULL, 0};
}

static uint64_t respout(enum reply_case op) {
    uint64_t h = 1;
    struct reply_atom tree[19];
    uint8_t data[44], out[128];
    for (unsigned i = 0; i < 2048; ++i) {
        size_t count = 1, cap = sizeof out;
        for (size_t j = 0; j < sizeof data; ++j) data[j] = 'a'+(i+j)%26;
        struct reply_atom value = atom(':', (int64_t)i-1024);
        struct reply_atom blob = {'$', 0, data, i%45};
        struct reply_atom line = {'+', 0, data, 2+i%20};
        switch (op) {
        case signed_edges:
            tree[0] = atom(':', i%2 ? INT64_MIN+i/2 : INT64_MAX-i/2);
            break;
        case lines:
            tree[0] = atom('*', 2);
            tree[1] = line;
            tree[2] = (struct reply_atom){'-', 0, data+11, 1+i%32};
            count = 3;
            break;
        case binary:
            data[0] = 0; data[1] = '\r'; data[2] = '\n';
            tree[0] = blob;
            break;
        case nullable:
            tree[0] = atom('*', 5);
            tree[1] = atom('_', 0);
            tree[2] = atom('#', i%2);
            tree[3] = atom('$', -1);
            tree[4] = atom('*', -1);
            tree[5] = value;
            count = 6;
            break;
        case map_set: case missing:
            tree[0] = atom('%', 2);
            tree[1] = line; tree[2] = value; tree[3] = blob;
            tree[4] = atom('~', 2);
            tree[5] = atom('#', i%2); tree[6] = atom('_', 0);
            count = op == missing ? 1+i%7 : 7;
            break;
        case empty:
            tree[0] = atom('*', 4);
            tree[1] = atom('*', 0); tree[2] = atom('~', 0);
            tree[3] = atom('%', 0); tree[4] = value;
            count = 5;
            break;
        case depth:
            count = 14+i%6;
            for (size_t j = 0; j+1 < count; ++j) tree[j] = atom('*', 1);
            tree[count-1] = value;
            break;
        case room:
            tree[0] = atom('*', 2); tree[1] = blob; tree[2] = value;
            count = 3;
            cap = i%60;
            break;
        case newline:
            data[i%23] = i%2 ? '\r' : '\n';
            tree[0] = line;
            break;
        case truth: tree[0] = atom('#', (int)(i%4)-1); break;
        case negative: tree[0] = atom(i%2 ? '~' : '*', -(int)(i%3)); break;
        case surplus: tree[0] = blob; tree[1] = value; count = 1+i%2; break;
        }
        memset(out, 0xcc, sizeof out);
        size_t bytes = format_reply(tree, count, out, cap);
        h = fold(fold(h, bytes), bytes <= cap ? bytes : 0);
        for (size_t j = 0; j < sizeof out; ++j) h = fold(h, out[j]);
    }
    return h;
}

void bench_respout(void) {
    uint64_t start;
    start = now_ns();
    measure("reply-signed-edges", 2048, start, respout(signed_edges), 0x7fb925992b341ca9);
    start = now_ns();
    measure("reply-lines", 2048, start, respout(lines), 0xa75a22b3b26ea489);
    start = now_ns();
    measure("reply-binary", 2048, start, respout(binary), 0x201286d22bcfe4e8);
    start = now_ns();
    measure("reply-nullable", 2048, start, respout(nullable), 0x1f26a78f2d95b618);
    start = now_ns();
    measure("reply-map-set", 2048, start, respout(map_set), 0x24cd82d097b8cb89);
    start = now_ns();
    measure("reply-empty", 2048, start, respout(empty), 0x53e11c6bbd23559a);
    start = now_ns();
    measure("reply-depth", 2048, start, respout(depth), 0xf8c1707a3cfa7aa0);
    start = now_ns();
    measure("reply-room", 2048, start, respout(room), 0x9080a16730a5795b);
    start = now_ns();
    measure("reply-newline", 2048, start, respout(newline), 0xb571d38f8109f957);
    start = now_ns();
    measure("reply-truth", 2048, start, respout(truth), 0xf96aaee783cdb001);
    start = now_ns();
    measure("reply-missing", 2048, start, respout(missing), 0xddfa009904a3f26c);
    start = now_ns();
    measure("reply-negative", 2048, start, respout(negative), 0x589bf941f18296f7);
    start = now_ns();
    measure("reply-surplus", 2048, start, respout(surplus), 0xbbdfee68ea3367f0);
}
