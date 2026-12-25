#include "bench.h"

enum { size = 64 * 1024 * 1024 };
const struct workload workload = {size, "bytes", UINT64_C(0x21d407726658f7cb)};
static unsigned char source[size], flags[size];

void prepare(void) {
    const char corpus[] = "fn verify(v: *Node) -> bool {\n"
        "\tif (v.len == 0) { return false; } // empty\n"
        "\tlog(\"range: \", [v.start, v.end]);\n"
        "\treturn v.end <= max;\n}\n";
    uint64_t seed = 2;
    for (size_t i = 0; i < size;) {
        size_t start = random64(&seed) % (sizeof corpus - 1);
        size_t n = sizeof corpus - 1 - start;
        if (n > size - i) n = size - i;
        memcpy(source + i, corpus + start, n);
        i += n;
    }
}

void run(void) {
    /* Classify token boundaries in parallel without data-dependent branches. */
    for (size_t i = 0; i < size; ++i) {
        unsigned char c = source[i];
        int space = (c == ' ') | ((unsigned char)(c - '\t') <= '\r' - '\t');
        int group = (c == '(') | (c == ')') | (c == '[') | (c == ']') |
                    (c == '{') | (c == '}');
        int punct = (c == ',') | (c == ':') | (c == ';');
        flags[i] = space | (group << 1) | (punct << 2) | ((c == '"') << 3);
    }
}

uint64_t checksum(void) {
    uint64_t h = 0;
    for (size_t i = 0; i < size; ++i) h = fold(h, flags[i]);
    return h;
}
