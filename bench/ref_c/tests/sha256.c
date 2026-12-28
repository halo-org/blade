#include "../sha256.c"
#include "cases.h"

static void vector(const char *msg, const char *expected) {
    char hex[65];
    sha256(digest, (const uint8_t *)msg, strlen(msg));
    for (int i = 0; i < 8; ++i) snprintf(hex + i * 8, 9, "%08x", digest[i]);
    check(!strcmp(hex, expected), "SHA-256 test vector");
}

int main(int argc, char **argv) {
    begin_cases(argc, argv);
    vector("", "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    vector("abc", "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    vector("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq",
           "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");

    /* Known answers for runs of 'a', checked independently with hashlib.
       Exercise both sides of the length-field and block boundaries. */
    static const struct { size_t n; const char *hex; } cases[] = {
        {55, "9f4390f8d30c2dd92ec9f095b65e2b9ae9b0a925a5258e241c9f1e910f734318"},
        {56, "b35439a4ac6f0948b6d6f9e3c6af0f5f590ce20f1bde7090ef7970686ec6738a"},
        {63, "7d3e74a05d7db15bce4ad9ec0658ea98e3f06eeecf16b4c6fff2da457ddc2f34"},
        {64, "ffe054fe7ae0cb6dc65c3af9b61d5209f439851db43d0ba5997337df154668eb"},
        {65, "635361c48bb9eab14198e76ea8ab7f1a41685d6ad62aa9146d301d4f17eb0ae0"},
        {119, "31eba51c313a5c08226adf18d4a359cfdfd8d2e816b13f4af952f7ea6584dcfb"},
        {120, "2f3d335432c70b580af0e8e1b3674a7c020d683aa5f73aaaedfdc55af904c21c"},
        {1000000, "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0"},
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        memset(input, 'a', cases[i].n);
        input[cases[i].n] = 0;
        vector((const char *)input, cases[i].hex);
    }

    /* The benchmark entry point is fixed at 64 MiB. Compare all eight
       output words, not just the two reported by the timing harness. */
    enum { span = 4097 };
    uint64_t seed = 101;
    memset(input, 0, sizeof input);
    for (int i = 0; i < span; ++i) {
        input[i] = (uint8_t)random64(&seed);
        input[size - 1 - i] = (uint8_t)random64(&seed);
    }
    feed(input, span);
    feed(input + size - span, span);
    run();
    observe(digest, sizeof digest);
    finish_cases();
}
