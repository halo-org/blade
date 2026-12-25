#define _GNU_SOURCE
#include "loop.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

enum { CAP = 4096, RSI = 6, RDI = 7 };
typedef struct {
    uint8_t *base;
    size_t size;
    const Plan *p;
    bool avx;
} Emitter;

static void emit(Emitter *e, const uint8_t *bytes, size_t n) {
    if (n > CAP - e->size) abort();
    memcpy(e->base + e->size, bytes, n);
    e->size += n;
}
#define PUT(...) emit(e, (uint8_t[]){__VA_ARGS__}, sizeof((uint8_t[]){__VA_ARGS__}))

static size_t branch(Emitter *e, uint8_t condition) {
    PUT(0x0f, condition, 0, 0, 0, 0);
    return e->size;
}

static void link_to(Emitter *e, size_t after, size_t destination) {
    int32_t rel = (int32_t)destination - (int32_t)after;
    memcpy(e->base + after - 4, &rel, sizeof rel);
}

// Low vector registers only. pp encodes the mandatory legacy prefix.
static void prefix(Emitter *e, unsigned pp, unsigned lhs, unsigned opcode) {
    if (e->avx) {
        PUT(0xc5, 0xfc ^ (lhs << 3) ^ pp, opcode);
    } else {
        if (pp) PUT(pp == 1 ? 0x66 : 0xf3);
        PUT(0x0f, opcode);
    }
}

static void binary(Emitter *e, unsigned pp, unsigned op, unsigned dst, unsigned rhs) {
    prefix(e, pp, dst, op);
    PUT(0xc0 | (dst << 3) | rhs);
}

// ModRM/SIB: [base + rax + disp8], with rax the byte induction variable.
static void mem(Emitter *e, unsigned reg, unsigned base, unsigned disp) {
    PUT((disp ? 0x44 : 0x04) | (reg << 3), base);
    if (disp) PUT(disp);
}

static void load(Emitter *e, unsigned reg, unsigned base, unsigned disp) {
    prefix(e, 2, 0, 0x6f); // movdqu
    mem(e, reg, base, disp);
}

static void with_y(Emitter *e, unsigned pp, unsigned op, unsigned reg, unsigned disp) {
    if (e->avx) {
        prefix(e, pp, reg, op);
        mem(e, reg, RDI, disp);
    } else {
        load(e, 5, RDI, disp);
        binary(e, pp, op, reg, 5);
    }
}

static void init(Emitter *e) {
    if (e->p->reduce) {
        for (unsigned i = 0; i < e->p->unroll; ++i)
            binary(e, 1, 0xef, i, i); // pxor accumulators
    }
    for (const enum Op *op = e->p->ops; *op; ++op) {
        if (*op == SCALE) {
            if (e->avx) PUT(0xc4,0xe2,0x7d,0x18,0xc0); // vbroadcastss ymm0,xmm0
            else PUT(0x0f,0xc6,0xc0,0);                // shufps xmm0,xmm0,0
        }
        if (*op == CLIP) {
            for (unsigned i = 0; i <= 1; ++i) {
                uint8_t b = i ? 209 : 17;
                PUT(0xb9,b,b,b,b); // mov ecx, replicated byte
                if (e->avx) PUT(0xc5,0xf9,0x6e,0xc1 | (i << 3));
                else PUT(0x66,0x0f,0x6e,0xc1 | (i << 3)); // movd xmm_i,ecx
                if (e->avx) PUT(0xc4,0xe2,0x7d,0x58,0xc0 | (i * 9));
                else PUT(0x66,0x0f,0x70,0xc0 | (i * 9),0);
            }
        }
    }
}

static void packed(Emitter *e, unsigned lane) {
    unsigned d = lane * e->p->vector_bytes;
    unsigned tmp = e->avx ? 4 + lane : 4;
    for (const enum Op *op = e->p->ops; *op; ++op) {
        switch (*op) {
        case LOAD_X: load(e, tmp, RSI, d); break;
        case SCALE: binary(e, 0, 0x59, tmp, 0); break;        // mulps
        case ADD_Y: with_y(e, 0, 0x58, tmp, d); break;       // addps
        case CLIP:
            binary(e, 1, 0xde, tmp, 0);                      // pmaxub
            binary(e, 1, 0xda, tmp, 1);                      // pminub
            break;
        case STORE_Y:
            prefix(e, 2, 0, 0x7f);                           // movdqu
            mem(e, tmp, RDI, d);
            break;
        case SUM_MEM:
            prefix(e, 1, lane, 0xfe);                       // vpaddd mem
            mem(e, lane, RSI, d);
            break;
        case DOT_Y:
            with_y(e, 1, 0xf5, tmp, d);                     // pmaddwd
            binary(e, 1, 0xfe, lane, tmp);
            break;
        case SUM_WORD: binary(e, 1, 0xfe, lane, tmp); break; // paddd
        default: abort();
        }
    }
}

static void vector_loop(Emitter *e, unsigned count) {
    unsigned stride = count * e->p->vector_bytes;
    PUT(0x48,0x89,0xd1);                   // rcx = byte extent
    PUT(0x48,0x83,0xe1,-stride);           // round down to whole blocks
    if (count == 1) PUT(0x48,0x39,0xc8);   // cleanup starts at nonzero rax
    size_t skip = branch(e, 0x84);         // je
    if (count > 1) while (e->size % 16) PUT(0x90);
    size_t loop = e->size;
    for (unsigned i = 0; i < count; ++i) packed(e, i);
    PUT(0x48,0x83,0xe8,-stride);           // sub rax,-stride
    PUT(0x48,0x39,0xc8);                   // cmp rax,rcx
    link_to(e, branch(e, 0x82), loop);     // jb
    link_to(e, skip, e->size);
}

static void combine(Emitter *e) {
    if (e->p->reduce) {
        binary(e, 1, 0xfe, 0, 1);
        binary(e, 1, 0xfe, 2, 3);
        binary(e, 1, 0xfe, 0, 2);
        if (e->avx) {
            PUT(0xc4,0xe3,0x7d,0x39,0xc1,1); // vextracti128 xmm1,ymm0,1
            PUT(0xc5,0xf9,0xfe,0xc1);        // vpaddd xmm0,xmm0,xmm1
        }
    }
    if (e->avx) PUT(0xc5,0xf8,0x77); // vzeroupper before legacy SSE
    if (e->p->reduce) {
        PUT(0x66,0x0f,0x70,0xc8,0x4e, 0x66,0x0f,0xfe,0xc1);
        PUT(0x66,0x0f,0x70,0xc8,0xb1, 0x66,0x0f,0xfe,0xc1);
        PUT(0x66,0x41,0x0f,0x7e,0xc0); // movd r8d,xmm0
    }
}

static void scalar(Emitter *e) {
    PUT(0x48,0x39,0xd0); // cmp rax,rdx
    size_t skip = branch(e, 0x84);
    size_t loop = e->size;
    for (const enum Op *op = e->p->ops; *op; ++op) {
        switch (*op) {
        case LOAD_X: case SUM_MEM:
            switch (e->p->type) {
            case F32: PUT(0xf3,0x0f,0x10,0x24,0x06); break; // movss xmm4,[x+i]
            case U32: PUT(0x8b,0x0c,0x06); break;
            case U8: PUT(0x0f,0xb6,0x0c,0x06); break;
            case I16: PUT(0x0f,0xbf,0x0c,0x06); break;
            }
            if (*op == SUM_MEM) PUT(0x41,0x01,0xc8);
            break;
        case SCALE: PUT(0xf3,0x0f,0x59,0xe0); break;
        case ADD_Y: PUT(0xf3,0x0f,0x58,0x24,0x07); break;
        case CLIP:
            PUT(0x80,0xf9,17, 0x73,2, 0xb1,17);   // cl = max(cl,17)
            PUT(0x80,0xf9,209, 0x76,2, 0xb1,209); // cl = min(cl,209)
            break;
        case STORE_Y:
            if (e->p->type == F32) PUT(0xf3,0x0f,0x11,0x24,0x07);
            else PUT(e->p->type == U8 ? 0x88 : 0x89,0x0c,0x07);
            break;
        case DOT_Y:
            PUT(0x44,0x0f,0xbf,0x0c,0x07); // movsx r9d,word [y+i]
            PUT(0x41,0x0f,0xaf,0xc9);      // imul ecx,r9d
            PUT(0x41,0x01,0xc8);           // add r8d,ecx
            break;
        case SUM_WORD: PUT(0x41,0x01,0xc8); break;
        default: abort();
        }
    }
    PUT(0x48,0x83,0xc0,1u << e->p->shift, 0x48,0x39,0xd0);
    link_to(e, branch(e, 0x82), loop);
    link_to(e, skip, e->size);
    if (e->p->reduce) PUT(0x44,0x89,0xc0); // eax = r8d
    else PUT(0x31,0xc0);
    PUT(0xc3);
}

Code lower(const Plan *plan) {
    void *p = mmap(NULL, CAP, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (p == MAP_FAILED) { perror("mmap"); exit(1); }
    Emitter state = {p, 0, plan, plan->vector_bytes == 32};
    Emitter *e = &state;
    PUT(0xf3,0x0f,0x1e,0xfa, 0x31,0xc0); // endbr64; xor eax,eax
    if (plan->shift) PUT(0x48,0xc1,0xe2,plan->shift); // rdx = n << shift
    if (plan->ops[0] == LOAD_X && plan->ops[1] == STORE_Y) {
        // Only proven disjoint copies reach this path. Use the forward
        // string engine for large copies, packed moves below 2 KiB.
        PUT(0x48,0x81,0xfa,0,8,0,0); // cmp rdx,2048
        PUT(0x72,6);                 // jb vector path
        PUT(0x48,0x89,0xd1);         // mov rcx,rdx
        PUT(0xf3,0xa4,0xc3);         // rep movsb; ret (eax already zero)
    }
    init(e);
    vector_loop(e, plan->unroll);
    PUT(0x48,0x39,0xd0);
    size_t full = branch(e, 0x84);
    vector_loop(e, 1);
    link_to(e, full, e->size);
    combine(e);
    scalar(e);
    if (mprotect(p, CAP, PROT_READ | PROT_EXEC)) { perror("mprotect"); exit(1); }
    return (Code){p, e->size, (KernelFn)p};
}

void destroy(Code code) {
    if (munmap(code.address, CAP)) { perror("munmap"); exit(1); }
}
