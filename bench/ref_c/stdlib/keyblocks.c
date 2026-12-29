#include "keyblocks.h"

#include <openssl/evp.h>

/* Public binary fixtures, not password storage parameters. */
uint64_t keyblocks_sample(uint64_t h, unsigned seed, unsigned width, unsigned saltlen, unsigned size) {
    uint8_t key[129], salt[64], out[99];
    for (unsigned i = 0; i < width; ++i) key[i] = (uint8_t)(seed + i*13);
    for (unsigned i = 0; i < saltlen; ++i) salt[i] = (uint8_t)(255 - i*23);
    memset(out, 165, sizeof out);
    int rounds = 3;
    int ok = PKCS5_PBKDF2_HMAC((const char *)key, (int)width, salt, (int)saltlen,
                               rounds, EVP_sha256(), (int)size, out+1);
    check(ok == 1, "PBKDF2 public vector");
    h = fold(h, ok);
    for (unsigned i = 0; i < size+2; ++i) h = fold(h, out[i]);
    return h;
}
