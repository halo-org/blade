#ifndef STDLIB_STREAMS_H
#define STDLIB_STREAMS_H

#include "reference.h"

size_t sexpr_events(const uint8_t *src, size_t n, uint64_t *hash);
struct reader { size_t capacity, start, end; };
int commit_input(struct reader *r, size_t n);
size_t read_line(struct reader *r, const uint8_t *src, uint8_t *out, size_t cap);
size_t config_roundtrip(const char *text, char *out, size_t cap, size_t *endpoint);

struct echo_frame { uint8_t data[64]; size_t have, sent; int ready; };
size_t frame_input(struct echo_frame *f, const uint8_t *data, size_t n);
int frame_ack(struct echo_frame *f, size_t n);

enum mux_kind { syn = 1, data_frame, grant };
struct channel { unsigned tx, rx, open; };
struct mux {
    struct channel streams[16];
    uint8_t inbox[67];
    size_t used;
    int odd;
};
size_t mux_send(struct mux *m, enum mux_kind kind, unsigned id, unsigned value,
                const uint8_t *payload, uint8_t wire[67]);
/* Return 0 for a partial frame, 1 on acceptance, -1 on error. */
int mux_step(struct mux *m, const uint8_t *data, size_t n);

#endif
