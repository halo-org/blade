#include "../sha256.c"

static void vector(const char *msg, const char *expected) {
    char hex[65];
    sha256(digest, (const uint8_t *)msg, strlen(msg));
    for (int i = 0; i < 8; ++i) snprintf(hex + i * 8, 9, "%08x", digest[i]);
    check(!strcmp(hex, expected), "SHA-256 test vector");
}

int main(void) {
    vector("", "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    vector("abc", "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    vector("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq",
           "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
}
