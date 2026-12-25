#include "proof.h"

static Word limit(Word width) { return UINT64_MAX >> (64 - 8*width); }

static bool name_ok(const char *s) {
    for (int i = 0; i < NAMES; ++i) {
        char c = s[i];
        if (!c) return i != 0;
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (i && c >= '0' && c <= '9') || c == '_')) return false;
    }
    return false;
}

static bool layout(const Interface *a) {
    if (!name_ok(a->name) || a->imports > IMPORTS || !a->exports || a->exports > EXPORTS)
        return false;
    for (size_t i = 0; i < a->imports; ++i) {
        const char *name = a->dep[i].name;
        if (!name_ok(name) || !strcmp(name,a->name) ||
            (i && strcmp(a->dep[i-1].name,name) >= 0)) return false;
    }
    for (size_t i = 0; i < a->exports; ++i) {
        const Contract *f = a->fn+i;
        if (!name_ok(f->name) || (i && strcmp(a->fn[i-1].name,f->name) >= 0)) return false;
        if (!f->width || f->width > 8 || (f->width & (f->width-1)) ||
            !f->align || f->align > f->width || (f->align & (f->align-1)) ||
            f->stride < f->width || f->stride % f->align ||
            f->input > limit(f->width) || f->lo > f->hi || f->hi > limit(f->width) ||
            !f->fuel || !f->stack || f->stack > STACK) return false;
    }
    return true;
}

static bool put(Buffer *b, const void *p, size_t n) {
    if (b->size > b->cap || n > b->cap-b->size) return false;
    memcpy(b->data+b->size,p,n);
    b->size += n;
    return true;
}
static bool number(Buffer *b, Word n) {
    do {
        uint8_t x = n & 127;
        n >>= 7;
        if (n) x |= 128;
        if (!put(b,&x,1)) return false;
    } while (n);
    return true;
}
static bool name(Buffer *b, const char *s) {
    size_t n = strlen(s);
    return number(b,n) && put(b,s,n);
}

bool put_interface(Buffer *b, const Interface *a) {
    if (!layout(a) || !put(b,"BIF\1",4) || !name(b,a->name) ||
        !put(b,a->manifest.bytes,32) || !number(b,a->imports)) return false;
    for (size_t i = 0; i < a->imports; ++i)
        if (!name(b,a->dep[i].name) || !put(b,a->dep[i].id.bytes,32)) return false;
    if (!number(b,a->exports)) return false;
    for (size_t i = 0; i < a->exports; ++i) {
        const Contract *f = a->fn+i;
        if (!name(b,f->name) || !number(b,f->width) || !number(b,f->align) ||
            !number(b,f->stride) || !number(b,f->input) || !number(b,f->lo) ||
            !number(b,f->hi) || !number(b,f->fuel) || !number(b,f->stack)) return false;
    }
    return true;
}

static void body_init(SHA256 *body) {
    sha_init(body);
    sha_write(body,"BCO\1",4);
}
bool begin_proof(Encoder *e, Buffer buf, Digest id) {
    e->buf = buf;
    body_init(&e->body);
    return put(&e->buf,"BPF\1",4) && put(&e->buf,id.bytes,32);
}
static bool instruction(Buffer *b, Rule op, Word x, Word y) {
    if ((unsigned)op > RANGE || !number(b,op)) return false;
    if (op >= CONST && !number(b,x)) return false;
    return op < CALL || number(b,y);
}
bool step(Encoder *e, Rule op, Word x, Word y) {
    size_t n = e->buf.size;
    if (!instruction(&e->buf,op,x,y)) return false;
    if (op != RANGE) sha_write(&e->body,e->buf.data+n,e->buf.size-n);
    return true;
}

typedef struct {
    Source src;
    SHA256 sha, *body;
    size_t pos, end, first;
    uint8_t data[4096];
} Reader;
/* The private bytecode is a subsequence of canonical proof bytes. Hash
 * contiguous runs directly, including runs split across input chunks. */
static void flush_body(Reader *r) {
    if (r->body) sha_write(r->body,r->data+r->first,r->pos-r->first);
}
static int refill(Reader *r) {
    flush_body(r);
    r->first = 0;
    int n = r->src.read(r->src.ctx,r->data,sizeof r->data);
    if (n <= 0) return n;
    if ((size_t)n > sizeof r->data) return -1;
    r->pos = 0;
    r->end = n;
    sha_write(&r->sha,r->data,n);
    return n;
}
static bool get(Reader *r, void *p, size_t n) {
    uint8_t *dst = p;
    while (n) {
        if (r->pos == r->end && refill(r) <= 0) return false;
        size_t k = r->end-r->pos;
        if (k > n) k = n;
        memcpy(dst,r->data+r->pos,k);
        r->pos += k;
        dst += k;
        n -= k;
    }
    return true;
}
static bool open_wire(Reader *r, Source src, const char *magic) {
    r->src = src;
    r->body = NULL;
    r->pos = r->end = 0;
    sha_init(&r->sha);
    uint8_t header[4];
    return get(r,header,4) && !memcmp(header,magic,4);
}
static bool at_end(Reader *r) { return r->pos == r->end && refill(r) == 0; }
static bool word(Reader *r, Word *v) {
    *v = 0;
    for (int shift = 0; shift < 64; shift += 7) {
        if (r->pos == r->end && refill(r) <= 0) return false;
        uint8_t x = r->data[r->pos++];
        if (shift == 63 && x > 1) return false;
        *v |= (Word)(x & 127) << shift;
        if (x < 128) return !shift || x != 0;
    }
    return false;
}
static bool read_name(Reader *r, char *s) {
    Word n;
    if (!word(r,&n) || n >= NAMES || !get(r,s,n) || memchr(s,0,n)) return false;
    s[n] = 0;
    return true;
}

bool get_interface(Source src, Public *out) {
    Reader r;
    Interface *a = &out->api;
    if (!open_wire(&r,src,"BIF\1") || !read_name(&r,a->name) ||
        !get(&r,a->manifest.bytes,32) || !word(&r,&a->imports) || a->imports > IMPORTS)
        return false;
    for (size_t i = 0; i < a->imports; ++i)
        if (!read_name(&r,a->dep[i].name) || !get(&r,a->dep[i].id.bytes,32)) return false;
    if (!word(&r,&a->exports) || a->exports > EXPORTS) return false;
    for (size_t i = 0; i < a->exports; ++i) {
        Contract *f = a->fn+i;
        if (!read_name(&r,f->name) || !word(&r,&f->width) || !word(&r,&f->align) ||
            !word(&r,&f->stride) || !word(&r,&f->input) || !word(&r,&f->lo) ||
            !word(&r,&f->hi) || !word(&r,&f->fuel) || !word(&r,&f->stack)) return false;
    }
    if (!at_end(&r) || !layout(a)) return false;
    out->id = sha_finish(&r.sha);
    return true;
}

static bool bound(const Job *j) {
    const Interface *a = &j->self->api;
    if (!same(j->policy,a->manifest) || j->n != a->imports || j->n > IMPORTS) return false;
    for (size_t i = 0; i < j->n; ++i) {
        const Public *d = j->dep[i];
        if (!d || !same(j->policy,d->api.manifest) || !same(a->dep[i].id,d->id) ||
            strcmp(d->api.name,a->dep[i].name)) return false;
    }
    return true;
}

/* Each instruction constructs an interval judgment. Checked arithmetic is
 * total on every value in that interval. RANGE may only weaken a judgment.
 * CALL is opaque: only the imported contract and its bounds are used. */
typedef struct { Word lo, hi; } Range;
static bool function(Reader *r, const Job *j, const Contract *f, SHA256 *body, int *left) {
    Range stack[STACK];
    size_t n = 0;
    Word fuel = f->fuel, max = limit(f->width);
    while (*left > 0) {
        --*left;
        Word x = 0, y = 0;
        if (r->pos == r->end && refill(r) <= 0) return false;
        uint8_t op = r->data[r->pos];
        if (op > RANGE) return false;
        if (op == RANGE) {
            flush_body(r);
            r->body = NULL;
            ++r->pos;
            if (!n || !word(r,&x) || !word(r,&y) || x > stack[n-1].lo ||
                y < stack[n-1].hi || y > max) return false;
            stack[n-1] = (Range){x,y};
            r->body = body;
            r->first = r->pos;
            continue;
        }
        ++r->pos;
        if ((op >= CONST && !word(r,&x)) || (op == CALL && !word(r,&y))) return false;
        if (op == END) return n == 1 && f->lo <= stack[0].lo && stack[0].hi <= f->hi;
        if (!fuel) return false;
        --fuel;
        if (op == ARG || op == CONST || op == DUP) {
            if (n == f->stack || x > max || (op == DUP && !n)) return false;
            stack[n] = op == ARG ? (Range){0,f->input} : op == CONST ? (Range){x,x} : stack[n-1];
            ++n;
        } else if (op == CALL) {
            if (!n || x >= j->n || y >= j->dep[x]->api.exports) return false;
            const Contract *c = &j->dep[x]->api.fn[y];
            if (f->width != c->width || stack[n-1].hi > c->input ||
                c->fuel > fuel || c->stack > f->stack - (n-1)) return false;
            fuel -= c->fuel;
            stack[n-1] = (Range){c->lo,c->hi};
        } else {
            if (n < 2) return false;
            Range b = stack[--n], a = stack[n-1];
            if (op == ADD) {
                if (a.hi > max-b.hi) return false;
                stack[n-1] = (Range){a.lo+b.lo,a.hi+b.hi};
            } else if (op == SUB) {
                if (a.lo < b.hi) return false;
                stack[n-1] = (Range){a.lo-b.hi,a.hi-b.lo};
            } else {
                if (b.hi && a.hi > max/b.hi) return false;
                stack[n-1] = (Range){a.lo*b.lo,a.hi*b.hi};
            }
        }
    }
    return false;
}

/* Bump this domain on any change to the trusted verifier semantics. The
 * public digest already binds the policy and ordered imported interfaces. */
static Digest action(const Job *j, Digest proof) {
    SHA256 s;
    sha_init(&s);
    sha_write(&s,"verify\1",7);
    sha_write(&s,j->self->id.bytes,32);
    sha_write(&s,j->body.bytes,32);
    sha_write(&s,proof.bytes,32);
    return sha_finish(&s);
}
bool replay(Source src, const Job *job, Receipt *out) {
    Reader r;
    Digest id;
    SHA256 body;
    *out = (Receipt){0};
    if (!bound(job) || !open_wire(&r,src,"BPF\1") || !get(&r,id.bytes,32) ||
        !same(id,job->self->id)) return false;
    body_init(&body);
    r.body = &body;
    r.first = r.pos;
    int left = STEPS;
    for (size_t i = 0; i < job->self->api.exports; ++i)
        if (!function(&r,job,&job->self->api.fn[i],&body,&left)) return false;
    if (!at_end(&r) || !same(sha_finish(&body),job->body)) return false;
    out->proof = sha_finish(&r.sha);
    out->key = action(job,out->proof);
    out->valid = true;
    return true;
}
bool cache_hit(const Receipt *cache, size_t count, const Job *job, Digest proof) {
    if (!bound(job)) return false;
    Digest key = action(job,proof);
    for (size_t i = 0; i < count; ++i)
        if (cache[i].valid && same(cache[i].key,key)) return true;
    return false;
}
