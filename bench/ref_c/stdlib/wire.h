#ifndef STDLIB_WIRE_H
#define STDLIB_WIRE_H

#include "reference.h"

int http_read(const uint8_t *wire, size_t n, uint64_t *hash);
size_t http_write(uint8_t *wire, size_t capacity, int response, int chunked,
                  const uint8_t *payload, size_t n);
void ws_mask(uint8_t *data, size_t n, uint32_t key, size_t offset);
size_t ws_write(uint8_t *wire, size_t capacity, size_t offset, int server, uint32_t key,
                const uint8_t *data, size_t n);
size_t ws_text(const uint8_t *wire, size_t n, int masked, uint8_t *data, size_t capacity);

struct h2 {
    uint8_t header[9];
    size_t used, length;
    uint32_t stream;
    int ready, needs_credit;
};
size_t h2_write(uint8_t *wire, size_t capacity, uint32_t stream, int headers,
                const uint8_t *data, size_t n);
int h2_read(struct h2 *r, const uint8_t *wire, size_t n, uint8_t *out, size_t capacity);
int h2_credit(struct h2 *r, size_t connection, size_t stream);

struct address { uint64_t hi, lo; unsigned family, bits; };
struct route { struct address network; unsigned value; };
int parse_network(const char *text, struct address *network);
struct route lookup(const struct route *routes, size_t n, struct address ip);

struct dns_answer { uint8_t owner[255], address[4]; size_t size; uint32_t ttl; };
int dns_read(const uint8_t *s, size_t n, struct dns_answer *answer);
int cbor_valid(const uint8_t *s, size_t n);
size_t html_link(const char *href, const uint8_t *text, size_t n, uint8_t *out, size_t capacity);
struct uri {
    uint8_t path[128], encoded[384], decoded[128];
    size_t length, used;
    unsigned port;
};
int uri_path(const char *text, struct uri *uri);


size_t dns_expand(const uint8_t *src, size_t n, size_t at, uint8_t name[255], size_t *size);
size_t dns_question(const uint8_t *name, size_t n, uint16_t type, uint8_t *out, size_t cap);
size_t decode_uri(const char *src, uint8_t *out, size_t cap);
size_t csv_quote(const uint8_t *src, size_t n, int last, uint8_t *out, size_t cap);
size_t resp_array(int value, uint8_t *out, size_t cap);
size_t cbor_integer(unsigned major, uint64_t arg, uint8_t *out, size_t cap);
#endif
