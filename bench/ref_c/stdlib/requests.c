#include "requests.h"

/* A partial framing line needs more input. A partial body is itself
   a data event. End events for fixed-length bodies consume no bytes. */
static uint64_t section(uint64_t h, size_t n, unsigned width, unsigned kind) {
    while (n > width) {
        h = fold(fold(h, width), kind == 5 ? 5 : 0);
        n -= width;
    }
    return fold(fold(h, n), kind);
}

uint64_t request_roundtrip(uint64_t h, unsigned n, unsigned seed, int chunked) {
    char message[300];
    const char *format = chunked
        ? "POST /echo HTTP/1.1\r\nHost: example.org\r\nTransfer-Encoding: chunked\r\n\r\n%x\r\n"
        : "POST /echo HTTP/1.1\r\nHost: example.org\r\nContent-Length: %u\r\n\r\n";
    int head = snprintf(message, sizeof message, format, n);
    const char *tail = !chunked ? "" : n ? "\r\n0\r\n\r\n" : "\r\n";
    size_t bytes = (size_t)head + n + strlen(tail);
    check(head > 0 && bytes <= sizeof message, "request size");
    for (unsigned j = 0; j < n; ++j) message[head+j] = (char)((seed+29*j) % 128);
    memcpy(message+head+n, tail, strlen(tail));
    h = fold(h, bytes);
    for (size_t j = 0; j < bytes; ++j) h = fold(h, (unsigned char)message[j]);

    unsigned width = 1 + (11*seed)%37;
    const unsigned events[] = {1, 2, 2, 3, 4};
    const char *p = message;
    for (unsigned j = 0; j < 4u + (unsigned)chunked; ++j) {
        const char *end = memchr(p, 10, (size_t)(message + head - p));
        check(end != NULL, "request line");
        h = section(h, (size_t)(end+1-p), width, events[j]);
        p = end+1;
    }
    if (n) h = section(h, n, width, 5);
    if (chunked && n) {
        h = section(h, 2, width, 4);
        h = section(h, 3, width, 4);
    }
    h = section(h, chunked ? 2 : 0, width, 6);
    return fold(fold(h, bytes-n), n);
}
