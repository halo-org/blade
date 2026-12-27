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
static uint64_t relative(Cursor *c, unsigned base) {
    uint64_t d = read_n(c,4);
    if (c->n > c->left) return UINT64_MAX;
    d = (d ^ 0x80000000u) - 0x80000000u;
    return base + c->n + d;
}
static int header(const Image *img, unsigned stub, int wide) {
    Cursor r = {img->data, img->length, 0, 0};
    if (img->count != 1 || img->rx[0].off || img->rx[0].size != img->length ||
        !bytes(&r,"7f454c4602010100 0000000000000000 02003e0001000000 7800400000000000"
                  "4000000000000000 0000000000000000 0000000040003800 0100000000000000"
                  "0100000005000000 0000000000000000 0000400000000000 0000400000000000") ||
        read_n(&r,8) != img->length || read_n(&r,8) != img->length || read_n(&r,8) != 4096 ||
        !bytes(&r,"4989e7 90909090 e8") || relative(&r,0) != stub ||
        !bytes(&r,"89c7 b8e7000000 0f05 bfff000000 b8e7000000 0f05") ||
        !bytes(&r,"5f 4891 5a 4839d1 0f83") || relative(&r,0) != TRAP ||
        (wide && !bytes(&r,"480fafce 4801c8")) || !bytes(&r,"57c3")) return 0;
    if (wide && (!bytes(&r,"483b4808 0f83") || relative(&r,0) != TRAP ||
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
    unsigned root = find(g,relative(&jump,0));
    if (root == count || (g->f[root].policy & 7) || g->f[root].drop) return 0;
    g->out->entry = root;
    return 1;
}

/* The wide entry probe saves R14 and RBX and retains the feature mask in
   XMM15. Fixed branches join at the restore or skip one conditional move. */
static int probe(Cursor *c) {
    return bytes(c,"4156 53 4531f6 31c0 0fa2 83f807 0f8264000000"
                   "b801000000 0fa2 4189c8 b807000000 31c9 0fa2 4489c2"
                   "81e200020800 81fa00020800 0f850a000000 4189de 4181e600000020"
                   "4181e000008018 4181f800008018 0f851e000000"
                   "31c9 0f01d0 25e6000000 3de6000000 0f8509000000"
                   "81e300000100 4109de 5b 66450f6efe 415e");
}

/* Match the optional instruction island as one closed region. The only
   exits are to the scalar fallback, a bounds trap and a 24-byte RET. */
static int sha_region(Cursor *c, unsigned start) {
    if (!bytes(c,"66440f7ef8 a900000020 0f84")) return 0;
    uint64_t slow = relative(c,start);
    if (!bytes(c,"488b4520 488b5518 488b4d10 4883780808 0f82") || relative(c,start) != TRAP ||
        !bytes(c,"48837a0840 0f82") || relative(c,start) != TRAP ||
        !bytes(c,"4883790840 0f82") || relative(c,start) != TRAP ||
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
                   "660f3a0ecaf0 660f3a0fd308 f30f7f08 f30f7f5010 31c0 c9 c21800") &&
           slow == start+c->n;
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

/* Extend the shared integer decoder locally, not the CT auditor. No op
   here can assign RSP, RBP, the wide fuel counters or a branch target. */
static Ins native_op(const uint8_t *p, unsigned n, unsigned saved, unsigned locals, unsigned drop) {
    Ins ins = decode(p,n);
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
        case 0xc1: case 0xd3:
            rm = modrm(&c,&field);
            if (rm.r != AX || (field != 4 && field != 5 && field != 7)) return ins;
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
static unsigned guarded(Cursor *c, unsigned start) {
    uint64_t dec = read_n(c,3);
    if (dec != 0xcbff40 && ((dec & 65535) != 0xff41 || dec < 0xccff41 || dec > 0xceff41)) return 0;
    if (!bytes(c,"0f88") || relative(c,start) != TRAP || read_n(c,1) != 0xe8) return 0;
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
    unsigned saved = 0;
    if (!g->wide && c.bytes[c.n] == 0x53) {
        ++saved; ++c.n;
        while (saved < 5 && c.n+2 <= end && c.bytes[c.n] == 0x41 &&
               c.bytes[c.n+1] == 0x53+saved) { ++saved; c.n += 2; }
    }
    unsigned base = 16+locals+8*saved;
    f->local = base;
    f->first = g->edges;
    if (i == g->out->entry && g->probe) {
        if (!probe(&c)) return 0;
        f->local += 16;
    }
    if (g->wide && c.n < end && c.bytes[c.n] == 0x66 && c.n+2 <= end && c.bytes[c.n+1] == 0x44) {
        if (!g->probe || f->policy || f->drop != 24 || !sha_region(&c,0)) return 0;
    }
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
        } else if (g->wide && left >= 2 && (*p == 0x40 || *p == 0x41) && p[1] == 0xff) {
            unsigned fuel = guarded(&c,0);
            if (!fuel || !call(g,f,fuel,relative(&c,0),&level) ||
                read_n(&c,3) != le(p,3)-0x80000) return 0;
            ++g->out->calls;
        } else if (left >= 3 && *p == 0x48 && (p[1] == 0x83 || p[1] == 0x81) && p[2] == 0xc4) {
            c.n += 3;
            uint64_t amount = read_n(&c,p[1] == 0x83 ? 1 : 4);
            if ((amount & 7) || amount > level-base || (p[1] == 0x83 && amount >= 128)) return 0;
            level -= amount;
        } else if (left >= 9 && le(p,8) == UINT64_C(0x0f050f000000e7b8) && p[8] == 0x0b) {
            c.n += 9;
        } else {
            Ins ins = native_op(p,left,saved,locals,f->drop);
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
    if (g.wide && !root->policy && root->end-root->start >= 10) {
        unsigned pc = root->start+(g.data[root->start+5] == 0x83 ? 8 : 11);
        g.probe = pc+2 <= root->end && g.data[pc] == 0x41 && g.data[pc+1] == 0x56;
    }
    for (unsigned i = 0; i < out->frames; ++i) if (!frame(&g,i)) return 0;
    return peaks(&g);
}
