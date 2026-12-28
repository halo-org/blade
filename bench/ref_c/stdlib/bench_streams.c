#define _POSIX_C_SOURCE 200809L
#include "streams.h"
#include "../timer.h"
#include <sys/socket.h>
#include <unistd.h>

static void parsing(void) {
    static const uint8_t expr[] =
        "(request (region \"South East\") (quantity 42) (shipping-code PLAN_YEARLY))";
    uint64_t hash = 1, start = now_ns();
    for (unsigned i = 0; i < 4096; ++i)
        check(sexpr_events(expr, sizeof expr - 1, &hash) == 15, "S-expression");
    measure("sexpr", 4096*(sizeof expr - 1), start, hash, 0x4ecbac3c170b4001);

    static const uint8_t row[] = "2025-07-12T10:15:23Z,34151,\"South East, Washington\","
        "\"Read \"\"latest\"\" edition\",plan-yearly\r\n";
    uint8_t out[128];
    hash = 1;
    start = now_ns();
    struct reader r = {sizeof row - 1, 0, 0};
    for (unsigned i = 0; i < 8192; ++i) {
        check(commit_input(&r, sizeof row - 1), "input commit");
        size_t n = read_line(&r, row, out, sizeof out);
        check(n == sizeof row - 1, "read line");
        hash = fold(hash, out[i % n]);
    }
    measure("buffered", 8192*(sizeof row - 1), start, hash, 0x5f742957c00390fd);
}

static uint64_t transfers(const uint8_t data[64]) {
    struct mux client = {.odd = 1}, server = {0};
    uint8_t wire[67];
    for (unsigned id = 1; id <= 15; id += 2) {
        size_t n = mux_send(&client, syn, id, 0, NULL, wire);
        check(n == 3 && mux_step(&server, wire, n) == 1, "mux open");
    }
    uint64_t hash = 1;
    for (unsigned i = 0; i < 65536; ++i) {
        unsigned id = 1 + 2*(i & 7);
        size_t n = mux_send(&client, data_frame, id, 64, data, wire);
        check(n == 67, "mux send");
        size_t split = i % 68;
        if (split) check(mux_step(&server, wire, split) == (split == n), "mux first part");
        if (split < n) check(mux_step(&server, wire + split, n - split) == 1, "mux second part");
        check(server.inbox[2] == 64 && server.inbox[1] == id, "mux payload");
        hash = fold(hash, (uint8_t)(id + server.inbox[3 + (i & 63)]));
        n = mux_send(&server, grant, id, 64, NULL, wire);
        check(n == 3 && mux_step(&client, wire, n) == 1, "mux credit");
        hash = fold(hash, client.inbox[2]);
    }
    return hash;
}

static uint64_t frames(const uint8_t wire[64]) {
    struct echo_frame f = {0};
    uint64_t hash = 1;
    for (unsigned i = 0; i < 131072; ++i) {
        size_t split = i & 63;
        check(frame_input(&f, wire, split) == split, "frame head");
        size_t n = frame_input(&f, wire + split, 64 - split);
        check(n == 64 - split && f.ready, "frame payload");
        hash = fold(hash, n + f.data[split]);
        check(frame_ack(&f, f.have) && !f.ready, "frame ack");
    }
    return hash;
}

static uint64_t echo(const uint8_t wire[64]) {
    int fd[2];
    check(socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0, fd) == 0,
          "reactor pair");
    struct echo_frame f = {0};
    uint8_t received[64];
    uint64_t hash = 1;
    for (unsigned i = 0; i < 8192; ++i) {
        check(send(fd[1], wire, 64, MSG_NOSIGNAL) == 64, "reactor client send");
        check(read(fd[0], received, 1) == 1 && frame_input(&f, received, 1) == 1, "header");
        size_t n = f.data[0];
        check(n < 64 && read(fd[0], received, n) == (ssize_t)n &&
              frame_input(&f, received, n) == n && f.ready, "reactor payload");
        check(send(fd[0], f.data, f.have, MSG_NOSIGNAL) == 64 && frame_ack(&f, 64), "echo");
        check(read(fd[1], received, 64) == 64, "reactor client read");
        hash = fold(hash, n + received[i & 63]);
    }
    check(close(fd[1]) == 0 && close(fd[0]) == 0, "reactor close");
    return hash;
}

void bench_streams(void) {
    parsing();
    uint8_t data[64];
    for (unsigned i = 0; i < 64; ++i) data[i] = 63 + 97*i;
    uint64_t start = now_ns();
    measure("mux", 65536*64, start, transfers(data), 0xfc7b527a239e0001);
    start = now_ns();
    measure("frames", 131072*64, start, frames(data), 0x806314fccbda0001);
    start = now_ns();
    measure("reactor", 8192*64, start, echo(data), 0xe54f9dff5250001);

    static const char config[] = "# settings\n[service]\nname = \"frontend\"\n"
        "endpoint = \"https://example.org/v1/query?lang=en#search\"\nport = 9443\n"
        "retry = true\nwindow = 64\n[client]\nname = \"metrics\"\ntimeout = 1200\n"
        "priority = -7\nkeep_alive = false\n";
    char out[512];
    uint64_t hash = 1;
    start = now_ns();
    for (unsigned i = 0; i < 8192; ++i) {
        size_t pos, n = config_roundtrip(config, out, sizeof out, &pos);
        check(n > 0 && n <= sizeof out && pos == 1, "config render");
        hash = fold(hash, pos + (uint8_t)out[i % n]);
    }
    measure("config", 8192*(sizeof config - 1), start, hash, 0x4ade557407389852);
}
