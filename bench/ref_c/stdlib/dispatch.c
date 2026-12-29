#include "dispatch.h"

/* Track the requested frame size and a countdown, not read and write offsets.
   The byte count is input length for input_bytes and progress for sent_bytes. */
struct plan dispatch(struct echo_session *c, enum signal_kind event, const uint8_t *data, size_t n) {
    size_t used = 0;
    if (c->mode == reading || c->mode == writing) {
        switch (event) {
        case input_bytes:
            if (c->mode == writing || !n) break;
            if (!c->size) {
                size_t total = 1u + data[0];
                if (total == 1 || total > sizeof c->bytes) {
                    used = 1;
                    c->mode = malformed;
                    break;
                }
                c->remaining = c->size = total;
            }
            used = n < c->remaining ? n : c->remaining;
            memcpy(c->bytes + c->size - c->remaining, data, used);
            c->remaining -= used;
            if (!c->remaining) {
                c->mode = writing;
                c->remaining = c->size;
            }
            break;
        case sent_bytes:
            if (c->mode != writing || n > c->remaining) c->mode = malformed;
            else if (!(c->remaining -= n)) {
                c->mode = c->draining ? finished : reading;
                c->size = 0;
            }
            break;
        case end_input:
            c->draining = 1;
            if (c->mode == reading) c->mode = c->size ? malformed : finished;
            break;
        case reset_peer: c->mode = reset; break;
        case idle_timeout: c->mode = expired; break;
        case would_block: break;
        }
    }
    if (c->mode >= finished) return (struct plan){c->mode, used, 0, 0};
    return (struct plan){c->mode, used, c->size - c->remaining, c->size ? c->size : 1};
}
