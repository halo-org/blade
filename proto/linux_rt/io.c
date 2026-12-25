#include "rt.h"

Result rt_fill(Buffer *r) {
    if (r->begin != r->end) return (Result){r->end - r->begin, 0};
    if (!r->cap) return (Result){0, RT_EINVAL};
    Result got;
    do got = rt_read(r->fd,r->data,r->cap); while (got.error == RT_EINTR);
    r->begin = 0;
    r->end = got.value;
    return got;
}

Result rt_flush(Buffer *w) {
    U64 start = w->begin;
    while (w->begin < w->end) {
        Result sent = rt_write(w->fd,w->data+w->begin,w->end-w->begin);
        if (sent.error == RT_EINTR) continue;
        if (!sent.value) return (Result){w->begin-start, sent.error ? sent.error : RT_EIO};
        w->begin += sent.value;
    }
    Result sent = {w->begin-start, 0};
    w->begin = w->end = 0;
    return sent;
}

Result rt_put(Buffer *w, const void *src, U64 n) {
    const Byte *p = src;
    U64 done = 0;
    if (!w->cap && n) return (Result){0, RT_EINVAL};
    while (done < n) {
        if (w->end == w->cap) {
            Result sent = rt_flush(w);
            if (sent.error) return (Result){done, sent.error};
        }
        U64 count = w->cap-w->end;
        if (count > n-done) count = n-done;
        for (U64 i = 0; i < count; ++i) w->data[w->end+i] = p[done+i];
        w->end += count;
        done += count;
    }
    return (Result){done, 0};
}

Result rt_decimal(Buffer *w, U64 x) {
    char text[20];
    unsigned n = sizeof text;
    do { text[--n] = '0' + x%10; x /= 10; } while (x);
    return rt_put(w,text+n,sizeof text-n);
}
Result rt_hex(Buffer *w, U64 x, unsigned min_digits) {
    char text[16];
    unsigned n = sizeof text;
    if (min_digits > n) return (Result){0, RT_EINVAL};
    do {
        text[--n] = "0123456789abcdef"[x & 15];
        x >>= 4;
    } while (x || sizeof text-n < min_digits);
    return rt_put(w,text+n,sizeof text-n);
}
