#include "native.h"
#include "decode.h"

/* BLADETV1: validate frame layouts, reachable instruction boundaries, stack
   joins and call-chain ceilings. Like the compiler, assume a well-behaved
   memory model (no writes over live control state) and Linux syscall ABI.
   Unlike verify.c, allow loops with equal stack heights at their headers.
   This independent subset does not infer CT from a policy bit. */
enum { MAX_FRAMES = 4096, MAX_EDGES = 65536, MAX_BODY = 65536,
       TRAP = 141, CHECK_INDEX = 153, CHECK_FIELD = 175,
       SMALL = 168, WIDE = 198, STUB = 28, ROW = 16, FOOTER = 16 };
typedef struct {
    unsigned start, end, policy, drop, local, first, last, repeat;
    uint64_t bound, peak, previous;
} Function;
typedef struct { unsigned index, level; } Edge;
typedef struct {
    const uint8_t *data;
    Native *out;
    unsigned wide, probe, edges;
    Function f[MAX_FRAMES];
    Edge edge[MAX_EDGES];
    unsigned depth[MAX_BODY], queue[MAX_BODY], tail;
} Graph;

static uint64_t read_n(Cursor *c, unsigned n) {
    if (c->n > c->left || n > c->left-c->n) {
        c->n = c->left+1;
        return UINT64_MAX;
    }
    c->n += n;
    return le(c->bytes+c->n-n,n);
}
static int bytes(Cursor *c, const char *hex) {
    while (*hex) {
        unsigned b = 0;
        if (*hex == ' ') { ++hex; continue; }
        for (unsigned i = 0; i < 2; ++i) {
            char digit = *hex++;
            b = b*16 + (digit < 'a' ? digit-'0' : digit-'a'+10);
        }
        if (read_n(c,1) != b || c->n > c->left) return 0;
    }
    return 1;
}
static uint64_t relative(Cursor *c) {
    uint64_t d = read_n(c,4);
    if (c->n > c->left) return UINT64_MAX;
    d = (d ^ 0x80000000u) - 0x80000000u;
    return c->n + d;
}
static int header(const Image *img, unsigned stub, int wide) {
    Cursor r = {img->data, img->length, 0, 0};
    if (img->count != 1 || img->rx[0].off || img->rx[0].size != img->length ||
        !bytes(&r,"7f454c4602010100 0000000000000000 02003e0001000000 7800400000000000"
                  "4000000000000000 0000000000000000 0000000040003800 0100000000000000"
                  "0100000005000000 0000000000000000 0000400000000000 0000400000000000") ||
        read_n(&r,8) != img->length || read_n(&r,8) != img->length || read_n(&r,8) != 4096 ||
        !bytes(&r,"4989e7 90909090 e8") || relative(&r) != stub ||
        !bytes(&r,"89c7 b8e7000000 0f05 bfff000000 b8e7000000 0f05") ||
        !bytes(&r,"5f 4891 5a 4839d1 0f83") || relative(&r) != TRAP ||
        (wide && !bytes(&r,"480fafce 4801c8")) || !bytes(&r,"57c3")) return 0;
    if (wide && (!bytes(&r,"483b4808 0f83") || relative(&r) != TRAP ||
                 !bytes(&r,"0fb6d2 480fafca 480308 4891c3"))) return 0;
    /* CALL at +127 enters a fuel initializer, not an ordinary function.
       Its final JMP (immediately before the table) must tail-enter a row. */
    r.n = stub;
    return bytes(&r,"bb01010000 41bc02000000 41bd01010000 41be01010000 e9");
}
static unsigned find(const Graph *g, uint64_t target) {
    unsigned lo = 0, hi = g->out->frames;
    while (lo < hi) {
        unsigned mid = (lo+hi)/2;
        if (g->f[mid].start == target) return mid;
        if (g->f[mid].start < target) lo = mid+1; else hi = mid;
    }
    return g->out->frames;
}
static int layout(Graph *g, const Image *img) {
    const uint8_t *d = img->data;
    size_t n = img->length;
    if (n < SMALL + STUB + ROW + FOOTER || memcmp(d+n-8,"BLADETV1",8)) return 0;
    uint64_t count = le(d+n-FOOTER,8);
    if (!count || count > MAX_FRAMES || count > (n-SMALL-STUB-FOOTER)/ROW) return 0;
    unsigned table = n-FOOTER-count*ROW, stub = table-STUB;
    unsigned start = le(d+table,4);
    g->wide = start == WIDE;
    if ((!g->wide && start != SMALL) || start >= stub || !header(img,stub,g->wide)) return 0;
    g->out->frames = count;
    for (unsigned i = 0; i < count; ++i) {
        const uint8_t *p = d+table+i*ROW;
        unsigned end = i+1 == count ? stub : le(p+ROW,4);
        unsigned policy = le(p+4,2), drop = le(p+6,2);
        if (end <= start || end > stub || end-start > MAX_BODY ||
            (policy != 8 && policy > (g->wide ? 4u : 0u)) ||
            drop > (g->wide ? 8200u : 0u) || (drop & 7)) return 0;
        g->f[i] = (Function){.start=start,.end=end,.policy=policy,.drop=drop,.bound=le(p+8,8)};
        start = end;
    }
    Cursor jump = {d,table,table-4,0};
    unsigned root = find(g,relative(&jump));
    if (root == count || (g->f[root].policy & 7) || g->f[root].drop) return 0;
    g->out->entry = root;
    return 1;
}

/* Both probes save RBX. The wide probe also saves R14 and retains the mask in
   XMM15. Fixed branches join at the restore or skip one conditional move. */
static int probe(Cursor *c, int wide) {
    if (wide && !bytes(c,"4156")) return 0;
    return bytes(c,"53 4531f6 31c0 0fa2 83f807 0f8264000000"
                   "b801000000 0fa2 4189c8 b807000000 31c9 0fa2 4489c2"
                   "81e200020800 81fa00020800 0f850a000000 4189de 4181e600000020"
                   "4181e000008018 4181f800008018 0f851e000000"
                   "31c9 0f01d0 25e6000000 3de6000000 0f8509000000"
                   "81e300000100 4109de 5b") && (!wide || bytes(c,"66450f6efe 415e"));
}

/* Match the optional instruction island as one closed region. The only
   exits are to the scalar fallback, a bounds trap and a width-specific RET. */
static int sha_region(Cursor *c, int wide) {
    if (!bytes(c,wide ? "66440f7ef8 a900000020 0f84" : "41f7c600000020 0f84")) return 0;
    uint64_t slow = relative(c);
    if (!bytes(c,"488b4520 488b5518 488b4d10 4883780808 0f82") || relative(c) != TRAP ||
        !bytes(c,"48837a0840 0f82") || relative(c) != TRAP ||
        !bytes(c,"4883790840 0f82") || relative(c) != TRAP ||
        !bytes(c,"488b00 488b12 488b09 f30f6f18 f30f6f5010 660f70dbb1 660f70d21b"
                 "660f6fcb 660f3a0fca08 660f3a0ed3f0 66440f6fc1 66440f6fca"
                 "f3440f6f1502000000 eb10 03020100070605040b0a09080f0e0d0c")) return 0;
    for (unsigned i = 0; i < 16; ++i) {
        unsigned lane = i % 4;
        if (i < 4) {
            if (!bytes(c,"f30f6f") || read_n(c,1) != 0x62+8*lane || read_n(c,1) != 16*lane ||
                !bytes(c,"66410f3800") || read_n(c,1) != 0xe2+8*lane) return 0;
        } else {
            unsigned next = (lane+1)%4, prev = (lane+3)%4;
            if (!bytes(c,"0f38cc") || read_n(c,1) != 0xe4+8*lane+next ||
                !bytes(c,"660f6f") || read_n(c,1) != 0xdc+prev ||
                !bytes(c,"660f3a0f") || read_n(c,1) != 0xdc+(lane+2)%4 ||
                !bytes(c,"04660ffe") || read_n(c,1) != 0xe3+8*lane ||
                !bytes(c,"0f38cd") || read_n(c,1) != 0xe4+8*lane+prev) return 0;
        }
        if (!bytes(c,"f30f6f81") || read_n(c,4) != 16*i || !bytes(c,"660ffe") ||
            read_n(c,1) != 0xc4+lane || !bytes(c,"0f38cbd1 660f70c00e 0f38cbca")) return 0;
    }
    return bytes(c,"66410ffec8 66410ffed1 660f70c91b 660f70d2b1 660f6fd9"
                   "660f3a0ecaf0 660f3a0fd308 f30f7f08 f30f7f5010 31c0 c9") &&
           bytes(c,wide ? "c21800" : "c3") && slow == c->n;
}

static int writable(int r, unsigned saved) {
    if (r == BX) return saved != 0;
    if (r >= R12) return (unsigned)(r-R12+1) < saved;
    return r >= 0 && r != SP && r != BP;
}
static int local_store(Arg a, unsigned width, unsigned locals, unsigned drop) {
    if (a.r != MEMORY || a.index != NO_REG) return 0;
    if (a.base == BP) return (-a.val <= locals && -a.val >= width) ||
                             (a.val >= 16 && a.val <= 16+drop-width);
    return a.base == DI || a.base == AX;
}

/* The small backend's feature-guarded partition returns directly or falls
   through to the ordinary save sequence. Check the exact internal loop,
   including both moves of the partition boundary and the masked tail. */
static int compress_lanes(Cursor *c, unsigned lane, int tail) {
    return bytes(c,"62f3") && read_n(c,1) == 0xfd-8*lane &&
           bytes(c,tail ? "4b1ec801 c5e447d1 4c29d6" : "481ec801 c5f844d1") &&
           bytes(c,"c5f893c1 f30fb8c0 62f2fd498b") && read_n(c,1) == 7+8*lane &&
           bytes(c,tail ? "488d34c6" : "488d74c6c0") && bytes(c,"62f2fd4a8b") &&
           read_n(c,1) == 6+8*lane && bytes(c,"488d3cc7");
}
static int partition(Cursor *c) {
    if (!bytes(c,"41f7c600000100 0f84")) return 0;
    uint64_t slow = relative(c);
    if (!bytes(c,"4c8b4528 8b7d20 8b7518 493b7008 0f87") || relative(c) != TRAP ||
        !bytes(c,"488d4710 4839f0 0f87") || relative(c) != slow ||
        !bytes(c,"4d8b00 498d3cf8 498d34f0 62f2fd48594502 62f1fe486f0f"
                 "62f1fe486f56ff 488d5740 488d4ec0")) return 0;
    unsigned loop = c->n;
    if (!bytes(c,"4989ca 4929d2 4983fa40 0f82")) return 0;
    uint64_t tail = relative(c);
    return bytes(c,"4c8d49c0 4c8d5f40 4c39da 490f43c9 4c0f42ca 4c8d5a40 490f42d3"
                   "62d1fe486f19") && compress_lanes(c,3,0) && bytes(c,"e9") &&
           relative(c) == loop && c->n == tail &&
           bytes(c,"62f1fe486f1a 4489d1 c1e903 b801000000 d3e0 ffc8 c5f892d8") &&
           compress_lanes(c,1,0) && compress_lanes(c,2,0) && compress_lanes(c,3,1) &&
           bytes(c,"4889f8 4c29c0 48c1e803 c5f877 c9 c3") && c->n == slow;
}

/* Recognize the entire SSE prefix search, not standalone SIMD opcodes or
   an unrestricted BSF. The final group may overlap the preceding one. */
static int prefix_search(Cursor *c) {
    if (!bytes(c,"8bbe") || read_n(c,4) > 65536 ||
        !bytes(c,"81f100000080 660f6ec1 660f70c000 660f76c9 660f72f11f b8")) return 0;
    uint64_t stop = read_n(c,4);
    unsigned cap = 4, base = 0;
    while (cap < 31 && stop != (1u << cap)) ++cap;
    if (cap == 31) return 0;
    for (unsigned i = 0; i < cap; i += 4) {
        unsigned offset = i+4 > cap ? cap-4 : i;
        if (!bytes(c,"f30f6f")) return 0;
        unsigned mod = read_n(c,1);
        uint64_t d = read_n(c,mod == 0x56 ? 1 : 4);
        if (!i) base = d;
        if (mod != (d < 128 ? 0x56u : 0x96u) || base > 65536 || d != base+offset*4 ||
            !bytes(c,"660fefd1 660f6fd8 660f66da 0f50d3") ||
            (i && (!bytes(c,"c1e2") || read_n(c,1) != offset)) || !bytes(c,"09d0")) return 0;
    }
    return bytes(c,"f7d0 0fbcc0 39f8 0f47c7 83f8") && read_n(c,1) == cap &&
           bytes(c,"0f87") && relative(c) == TRAP;
}

static int below_loop(Cursor *c, unsigned loop) {
    if (!bytes(c,"72")) return 0;
    uint64_t d = read_n(c,1);
    return c->n <= c->left && d >= 128 && c->n + d == loop + 256;
}

static int shuffle(Cursor *c, unsigned count, uint64_t slow) {
    if (!count || count > INT32_MAX || (count & 31) || !bytes(c,"4889f8 4829f0 483d") ||
        read_n(c,4) != count || !bytes(c,"0f82") || relative(c) != slow ||
        !bytes(c,"e950000000")) return 0;
    unsigned data = c->n;
    if (c->left-data < 80 || !bytes(c,"0f0f0f0f0f0f0f0f 0f0f0f0f0f0f0f0f")) return 0;
    c->n = data+80; /* Four 16-byte tables skipped by the fixed JMP. */
    for (unsigned i = 0; i < 5; ++i)
        if (!bytes(c,"c4e27d5a") || read_n(c,1) != 5+8*i || relative(c) != data+16*i) return 0;
    if (!bytes(c,"31c9")) return 0;
    unsigned loop = c->n;
    return bytes(c,"c5fe6f2c0e c5cd71d504 c5d5dbe8 c5cddbf0 c4e27500fd c4626d00c6"
                   "c4c145dbf8 c4626500cd c4625d00d6 c44135dbca c4c145ebf9"
                   "c5fe7f3c0f 83c120 81f9") && read_n(c,4) == count && below_loop(c,loop);
}

/* Four paired accumulators in XMM8..15 at the same homes on load and store. The
   fourth occupies [-128,-96) within the already allocated local area. */
static int accumulators(Cursor *c, unsigned op) {
    static const char *const home[] = {"4c89c8","4c89d0","4c89d8","488d4580"};
    for (unsigned i = 0; i < 4; ++i)
        if (!bytes(c,home[i]) || !bytes(c,"c578") || read_n(c,1) != op ||
            read_n(c,1) != i*16 || !bytes(c,"c578") || read_n(c,1) != op ||
            read_n(c,1) != i*16+0x48 || read_n(c,1) != 16) return 0;
    return 1;
}
static int dot(Cursor *c, unsigned count, unsigned locals) {
    if (locals < 128 || !count || count > 16777215*32 || (count & 31) ||
        !accumulators(c,0x10) || !bytes(c,"488d96") || read_n(c,4) != count*4) return 0;
    unsigned loop = c->n;
    for (unsigned i = 0; i < 8; ++i)
        if (!bytes(c,"c5f810") || read_n(c,1) != 0x46+8*i || read_n(c,1) != 16*i) return 0;
    for (unsigned i = 0; i < 8; ++i)
        if (!bytes(c,"c5") || read_n(c,1) != 0xf8-8*i || !bytes(c,"59") ||
            read_n(c,1) != 0x47+8*i || read_n(c,1) != 16*i) return 0;
    if (!bytes(c,"4883ee80 4883ef80")) return 0;
    for (unsigned i = 0; i < 8; ++i)
        if (!bytes(c,"c5") || read_n(c,1) != 0x38-8*i || !bytes(c,"58") ||
            read_n(c,1) != 0xc0+9*i) return 0;
    return bytes(c,"4839d6") && below_loop(c,loop) && accumulators(c,0x11);
}

/* All four AVX2 checks restore RBX before leaving. Both slice lengths and
   the loop bound agree. The only successors are the scalar fallback and
   its continuation; neither may enter the region interior. */
static int vector(Cursor *c, unsigned saved, unsigned locals, uint64_t *done) {
    unsigned start = c->n;
    if (!bytes(c,"53 31c0 0fa2 5b 83f807 0f82")) return 0;
    uint64_t slow = relative(c);
    if (slow > start+512 || slow >= c->left ||
        !bytes(c,"53 b801000000 0fa2 81e100000018 81f900000018 5b 0f85") || relative(c) != slow ||
        !bytes(c,"31c9 0f01d0 2406 3c06 0f85") || relative(c) != slow ||
        !bytes(c,"53 b807000000 31c9 0fa2 f6c320 5b 0f84") || relative(c) != slow) return 0;
    unsigned count = 0;
    for (unsigned i = 0; i < 2; ++i) {
        if (!bytes(c,"4c89")) return 0;
        unsigned m = read_n(c,1);
        if ((m & 0xc7) != 0xc0 || !writable(R8+(m >> 3 & 7),saved) ||
            !bytes(c,"488b5008 488b00 4881fa")) return 0;
        uint64_t size = read_n(c,4);
        if ((i && size != count) || !bytes(c,"0f82") || relative(c) != slow ||
            !bytes(c,i ? "4889c7" : "4889c6")) return 0;
        count = size;
    }
    if (c->n >= c->left) return 0;
    int valid = c->bytes[c->n] == 0x48 ? shuffle(c,count,slow) : dot(c,count,locals);
    if (!valid) return 0;
    if (!bytes(c,"c5f877 e9")) return 0;
    *done = relative(c);
    return c->n == slow && *done > slow && *done < c->left;
}

/* Only the small non-CT backend emits these stores. Require the tuned
   dword form, an ordinary base, no index and at most a disp8. R12 needs
   the canonical no-index SIB, R13 an explicit displacement. Never extend
   the ordinary frame/argument store rules to indexed memory. */
static int tuned_store(const uint8_t *p, Ins i, unsigned saved) {
    if (i.op != MOV || i.width != 4 || i.d.r != MEMORY || i.d.index != NO_REG ||
        !writable(i.d.base,saved)) return 0;
    unsigned prefix = (*p & 0xf0) == 0x40;
    if (prefix && (*p == 0x40 || (*p & 2))) return 0;
    unsigned op = p[prefix], m = p[prefix+1];
    if (m >= 128 || ((m & 7) == SP && (i.d.base != R12 || p[prefix+2] != 0x24))) return 0;
    if (op == 0x89) return writable(i.s.r,saved);
    return op == 0xc7 && !(m & 56) && !(prefix && (*p & 4));
}

/* Extend the shared integer decoder locally, not the CT auditor. No op
   here can assign RSP, RBP, the wide fuel counters or a branch target. */
static Ins native_op(const uint8_t *p, unsigned n, unsigned saved, unsigned locals,
                     const Function *f, int wide) {
    unsigned drop = f->drop;
    int ct = f->policy == 8, tuned = !wide && !ct;
    Ins ins = decode(p,n);
    if (tuned && tuned_store(p,ins,saved)) return ins;
    /* Only BL or an extended low byte to [RAX], never a frame slot. */
    if (ct && saved && n >= 2 && le(p,2) == 0x1888) return (Ins){.op=NOP,.len=2};
    if (ct && n >= 3 && le(p,2) == 0x8844 && !(p[2] & 0xc7) &&
        writable(R8+(p[2] >> 3),saved)) return (Ins){.op=NOP,.len=3};
    if (ct && n >= 3 && le(p,3) == 0xd0f748) return (Ins){.op=NOP,.len=3}; /* NOT RAX */
    if (ct && n >= 2 && le(p,2) == 0xc8d3) return (Ins){.op=NOP,.len=2}; /* ROR EAX,CL */
    if (ct && n >= 2 && le(p,2) == 0xd0f7) return (Ins){.op=NOP,.len=2}; /* NOT EAX */
    if (tuned && n >= 3 && *p == 0x0f) {
        switch (le(p+1,2)) {
        case 0x0010: case 0x1110: case 0x0011: /* MOVUPS */
        case 0xc258: case 0xcb58: case 0xc259: case 0xcb59: /* ADDPS / MULPS */
            return (Ins){.op=NOP,.len=3};
        case 0x4810: case 0x5910: case 0x4811:
            if (n >= 4 && p[3] == 16) return (Ins){.op=NOP,.len=4};
            break;
        }
    }
    if (tuned && n >= 4) {
        switch (le(p,4)) {
        case 0x2a0f48f3: /* CVTSI2SS XMM0,RAX */
            if (n >= 5 && p[4] == 0xc0) return (Ins){.op=NOP,.len=5};
            break;
        case 0xc06e0f66: case 0xc96e0f66: case 0xc07e0f66: /* MOVD */
        case 0xc15e0ff3: case 0xc1580ff3: /* DIVSS / ADDSS XMM0,XMM1 */
            return (Ins){.op=NOP,.len=4};
        }
    }
    if (tuned && n >= 2) {
        switch (le(p,2)) {
        case 0xc208: case 0xd020: return (Ins){.op=NOP,.len=2}; /* OR / AND */
        case 0x8040: /* CMP DIL,imm8 */
            if (n >= 4 && p[2] == 0xff) return (Ins){.op=NOP,.len=4};
            break;
        case 0x6b4d: /* IMUL R10,R10,imm8 */
            if (n >= 4 && p[2] == 0xd2) return (Ins){.op=NOP,.len=4};
            break;
        case 0xb70f: /* MOVZX EDI,word [RAX+RCX] */
            if (n >= 4 && le(p+2,2) == 0x083c) return (Ins){.op=NOP,.len=4};
            break;
        case 0x6349: /* MOVSXD RAX,dword [R14+RCX*4+disp8] */
            if (n >= 5 && le(p+2,2) == 0x8e44 && writable(R14,saved)) return (Ins){.op=NOP,.len=5};
            break;
        }
    }
    if (ins.op == BAD) {
        Cursor c = {p,n < 15 ? n : 15,0,0};
        unsigned op = take(&c,1);
        if (op == 0x48) { c.rex = 0x48; op = take(&c,1); }
        int field;
        Arg rm;
        switch (op) {
        case 0xb0: case 0xb2: take(&c,1); break; /* AL, DL */
        case 0x91: case 0xa5: case 0xab: if (!c.rex) return ins; break;
        case 0xf3:
            if (c.rex || n < 2 || (p[1] != 0xa4 && p[1] != 0xaa)) return ins;
            take(&c,1); break;
        case 0x66: case 0x88:
            if (c.rex || (op == 0x66 && take(&c,1) != 0x89)) return ins;
            rm = modrm(&c,&field);
            if (field != AX || !local_store(rm,op == 0x66 ? 2 : 1,locals,drop)) return ins;
            break;
        case 0xc6: case 0x80:
            if (c.rex) return ins;
            rm = modrm(&c,&field);
            if (op == 0xc6 ? field || !local_store(rm,1,locals,drop) : field != 7) return ins;
            take(&c,1); break;
        case 0x63: case 0x69: case 0x6b:
            if (!c.rex && op == 0x63) return ins;
            rm = modrm(&c,&field);
            if (field > DX || (op != 0x63 && rm.r != field)) return ins;
            if (op != 0x63) take(&c,op == 0x69 ? 4 : 1);
            break;
        case 0xc1: case 0xd1: case 0xd3:
            rm = modrm(&c,&field);
            if (field != 4 && field != 5 && field != 7) return ins;
            if (!writable(rm.r,saved) || (op == 0xd1 && !tuned)) return ins;
            if (rm.r != AX && (op == 0xd3 || !(ct || tuned))) return ins;
            if (op == 0xc1) take(&c,1);
            break;
        case 0xf7:
            if (!c.rex || take(&c,1) != 0xda) return ins;
            break;
        case 0x0f:
            op = take(&c,1);
            if (!c.rex && op == 0xc8) break;
            if (c.rex ? op != 0xbe && op != 0xbf : op != 0xb7) return ins;
            rm = modrm(&c,&field);
            if (field > CX || (rm.r >= 0 && rm.r != AX)) return ins;
            break;
        default: return ins;
        }
        if (c.n > c.left) return ins;
        return (Ins){.op=NOP,.len=c.n};
    }
    switch (ins.op) {
    case BAD: case NOP: case RET: case LEAVE: break;
    case CALL: case JMP: case JCC:
        if (ins.d.r == IMMEDIATE && (p[0] & 0xf0) != 0x40) return ins;
        break;
    case PUSH:
        if (ins.d.r == IMMEDIATE || ins.d.r == AX || ins.d.r == DX || ins.d.r == DI ||
            (ins.d.r >= R8 && ins.d.r <= R11) ||
            (ins.d.r == MEMORY && (ins.d.base == BP || ins.d.base == AX))) return ins;
        break;
    case POP:
        if (writable(ins.d.r,0) && ins.d.r <= R11) return ins;
        break;
    case SYSCALL: case SIGN: case CMP: case TEST: case DIV: return ins;
    default:
        if (writable(ins.d.r,saved)) return ins;
        if ((ins.op == MOV || ins.op == INC) && local_store(ins.d,ins.width,locals,drop)) return ins;
        if ((ins.op == ADD || ins.op == SUB) && ins.s.r == IMMEDIATE &&
            ins.d.r == MEMORY && ins.d.base == AX && ins.d.index == NO_REG && ins.d.val == 0) return ins;
        break;
    }
    return (Ins){0};
}

/* The only wide recursion gate is DEC; JS trap; CALL row; INC with the
   same counter. No CFG successor may enter the middle of this sequence. */
static unsigned guarded(Cursor *c) {
    uint64_t dec = read_n(c,3);
    if (dec != 0xcbff40 && ((dec & 65535) != 0xff41 || dec < 0xccff41 || dec > 0xceff41)) return 0;
    if (!bytes(c,"0f88") || relative(c) != TRAP || read_n(c,1) != 0xe8) return 0;
    return (dec >> 16) - 202;
}
static int call(Graph *g, Function *f, unsigned fuel, uint64_t dest, unsigned *level) {
    unsigned j = find(g,dest);
    if (j == g->out->frames) return 0;
    Function *callee = g->f+j;
    if (fuel != (callee->policy & 7) ||
        (f->policy == 8 && callee->policy != 8) || *level < callee->drop) return 0;
    if (callee == f && fuel > 1) {
        unsigned extra = *level * (fuel == 2 ? 1 : 256);
        if (extra > f->repeat) f->repeat = extra;
    } else {
        if (g->edges == MAX_EDGES) return 0;
        g->edge[g->edges++] = (Edge){j,*level};
    }
    *level -= callee->drop;
    return 1;
}
static int enqueue(Graph *g, unsigned first, unsigned end, uint64_t pc, unsigned level) {
    if (pc < first || pc >= end) return 0;
    unsigned k = pc-first;
    if (g->depth[k]) return g->depth[k] == level;
    g->depth[k] = level;
    g->queue[g->tail++] = pc;
    return 1;
}
static int epilogue(Cursor *c, unsigned saved, unsigned drop) {
    while (saved > 1) {
        if (read_n(c,1) != 0x41 || read_n(c,1) != 0x5c+saved-2) return 0;
        --saved;
    }
    if (saved && read_n(c,1) != 0x5b) return 0;
    return drop ? bytes(c,"c9c2") && read_n(c,2) == drop : bytes(c,"c9c3");
}
static int frame(Graph *g, unsigned i) {
    Function *f = g->f+i;
    unsigned start = f->start, end = f->end;
    g->out->pc = start;
    Cursor c = {g->data,end,start,0};
    if (!bytes(&c,"554889e548")) return 0;
    unsigned op = read_n(&c,1);
    if ((op != 0x81 && op != 0x83) || read_n(&c,1) != 0xec) return 0;
    unsigned locals = read_n(&c,op == 0x81 ? 4 : 1);
    if (locals > (op == 0x81 ? 1048576u : 127u) || c.n >= end) return 0;
    if (op == 0x83) ++g->out->compact;
    if (f->policy == 8 && (locals > 2928 || (locals & 7))) return 0;
    int entry_probe = i == g->out->entry && g->probe;
    if (entry_probe && !probe(&c,g->wide)) return 0;
    if (g->wide && c.n+2 <= end && le(c.bytes+c.n,2) == 0x4466) {
        if (!g->probe || f->policy || f->drop != 24 || !sha_region(&c,1)) return 0;
    }
    if (!g->wide && c.n+3 <= end && le(c.bytes+c.n,3) == 0xc6f741) {
        if (!g->probe) return 0;
        int valid = f->policy == 8 ? sha_region(&c,0) : partition(&c);
        if (!valid) return 0;
    }
    unsigned saved = 0;
    if (!g->wide && c.n < end && c.bytes[c.n] == 0x53 &&
        (c.n+5 > end || le(c.bytes+c.n,5) != UINT64_C(0xa20fc03153))) {
        ++saved; ++c.n;
        while (saved < 5 && c.n+2 <= end && c.bytes[c.n] == 0x41 &&
               c.bytes[c.n+1] == 0x53+saved) { ++saved; c.n += 2; }
        if (g->probe && saved > 3) return 0;
    }
    unsigned base = 16+locals+8*saved;
    f->local = base;
    f->first = g->edges;
    if (entry_probe && !saved) f->local += g->wide ? 16 : 8;
    unsigned first = c.n;
    if (first >= end) return 0;
    for (unsigned k = 0; k < end-first; ++k) g->depth[k] = 0;
    g->tail = 0;
    if (!enqueue(g,first,end,first,base)) return 0;
    for (unsigned j = 0; j < g->tail; ++j) {
        unsigned pc = g->queue[j], level = g->depth[pc-first];
        const uint8_t *p = g->data+pc;
        unsigned left = end-pc, terminal = 0;
        g->out->pc = c.n = pc;
        ++g->out->instructions;
        if (*p == 0xc9 || *p == 0x5b || (left >= 2 && *p == 0x41 && p[1] >= 0x5c && p[1] <= 0x5f)) {
            if (level != base || !epilogue(&c,saved,f->drop)) return 0;
            terminal = 1;
        } else if (!g->wide && !f->policy && left >= 4 && le(p,4) == 0x0fc03153) {
            uint64_t done;
            if (!vector(&c,saved,locals,&done) || !enqueue(g,first,end,done,level)) return 0;
            if (level+8 > f->local) f->local = level+8;
        } else if (!g->wide && !f->policy && left >= 8 && le(p,2) == 0xbe8b &&
                   le(p+6,2) == 0xf181) {
            if (!prefix_search(&c)) return 0;
        } else if (g->wide && left >= 2 && (*p == 0x40 || *p == 0x41) && p[1] == 0xff) {
            unsigned fuel = guarded(&c);
            if (!fuel || !call(g,f,fuel,relative(&c),&level) ||
                read_n(&c,3) != le(p,3)-0x80000) return 0;
            ++g->out->calls;
        } else if (left >= 3 && *p == 0x48 && (p[1] == 0x83 || p[1] == 0x81) && p[2] == 0xc4) {
            c.n += 3;
            uint64_t amount = read_n(&c,p[1] == 0x83 ? 1 : 4);
            if ((amount & 7) || amount > level-base || (p[1] == 0x83 && amount >= 128)) return 0;
            level -= amount;
        } else if (g->wide && left >= 6 && le(p,6) == UINT64_C(0x07110f00100f)) {
            /* Private aggregate transfer: MOVUPS [rax] to xmm0, then [rdi]. */
            c.n += 6;
        } else if (g->wide && left >= 14 && le(p,7) == UINT64_C(0x1048100f00100f) &&
                   le(p+7,7) == UINT64_C(0x104f110f07110f)) {
            /* Both halves of a 32-byte aggregate are read before either store. */
            c.n += 14;
        } else if (left >= 9 && le(p,8) == UINT64_C(0x0f050f000000e7b8) && p[8] == 0x0b) {
            c.n += 9;
        } else {
            Ins ins = native_op(p,left,saved,locals,f,g->wide);
            if (ins.op == BAD) return 0;
            c.n += ins.len;
            uint64_t target = c.n + ins.d.val;
            switch (ins.op) {
            case PUSH: level += 8; break;
            case POP: if (level < base+8) return 0; level -= 8; break;
            case CALL:
                ++g->out->calls;
                if (target == CHECK_INDEX || (g->wide && target == CHECK_FIELD)) {
                    if (level+8 > f->local) f->local = level+8;
                    if (target == CHECK_INDEX) level -= 8;
                } else if (!call(g,f,0,target,&level)) return 0;
                break;
            case JMP: case JCC:
                if (ins.len == 2) ++g->out->compact;
                ++g->out->branches;
                terminal = ins.op == JMP;
                if ((terminal || target != TRAP) && !enqueue(g,first,end,target,level)) return 0;
                break;
            default: break;
            }
        }
        if (level < base || c.n <= pc || c.n > end) return 0;
        for (unsigned k = pc+1; k < c.n; ++k) {
            if (g->depth[k-first]) return 0;
            g->depth[k-first] = UINT32_MAX;
        }
        if (level > f->local) f->local = level;
        if (!terminal && !enqueue(g,first,end,c.n,level)) return 0;
    }
    f->last = g->edges;
    return 1;
}

/* After removing shared-fuel edges and the bounded self edges folded by
   call(), the rest must be a DAG. Process callees first each round; a
   shared call consumes one of the 257 units initialized by the shim. */
static int peaks(Graph *g) {
    unsigned n = g->out->frames, *in = g->depth, *order = g->queue;
    for (unsigned i = 0; i < n; ++i) in[i] = 0;
    for (unsigned i = 0; i < g->edges; ++i) {
        unsigned j = g->edge[i].index;
        if (g->f[j].policy != 1) ++in[j];
    }
    unsigned count = 0;
    for (unsigned i = 0; i < n; ++i) if (!in[i]) order[count++] = i;
    for (unsigned i = 0; i < count; ++i) {
        Function *f = g->f+order[i];
        for (unsigned k = f->first; k < f->last; ++k) {
            unsigned j = g->edge[k].index;
            if (g->f[j].policy != 1 && --in[j] == 0) order[count++] = j;
        }
    }
    if (count != n) return 0;
    for (unsigned fuel = 0; fuel <= 257; ++fuel) {
        for (unsigned i = n; i; --i) {
            Function *f = g->f+order[i-1];
            uint64_t peak = f->local;
            for (unsigned k = f->first; k < f->last; ++k) {
                Edge e = g->edge[k];
                Function *to = g->f+e.index;
                uint64_t bytes = e.level+(to->policy == 1 ? to->previous : to->peak);
                if (bytes > peak) peak = bytes;
            }
            f->peak = peak+f->repeat;
            if (f->peak > f->bound) {
                g->out->pc = f->start;
                return 0;
            }
        }
        unsigned changed = 0;
        for (unsigned i = 0; i < n; ++i) {
            Function *f = g->f+i;
            if (f->policy == 1 && f->previous != f->peak) {
                f->previous = f->peak;
                changed = 1;
            }
        }
        if (!changed) break;
    }
    g->out->peak = g->f[g->out->entry].peak;
    return 1;
}

int audit_native(const Image *img, Native *out) {
    static Graph g;
    *out = (Native){0};
    g.out = out;
    g.data = img->data;
    g.edges = g.probe = 0;
    if (!layout(&g,img)) return 0;
    Function *root = g.f+out->entry;
    if (!root->policy && root->end-root->start >= 10) {
        unsigned pc = root->start+(g.data[root->start+5] == 0x83 ? 8 : 11);
        g.probe = g.wide ? pc+2 <= root->end && le(g.data+pc,2) == 0x5641 :
                          pc+4 <= root->end && le(g.data+pc,4) == 0xf6314553;
    }
    for (unsigned i = 0; i < out->frames; ++i) if (!frame(&g,i)) return 0;
    return peaks(&g);
}
