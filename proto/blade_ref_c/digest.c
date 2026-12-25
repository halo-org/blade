/* Use the checked-in reference implementation, not an external library. */
#include "../../bench/ref_c/sha256.c"
void sha_hex(char out[65], const void *data, size_t n) {
    uint32_t words[8];
    sha256(words, data, n);
    for (int i = 0; i < 8; i++) snprintf(out + i * 8, 9, "%08x", words[i]);
}
