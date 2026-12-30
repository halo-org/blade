#include "decode.h"

/* Two pinned, public-input seed contracts. The exact bytes authorize
   stack-neutral scalar summaries, non-aliasing output stores, and the
   Linux syscall ABI. They do not supply a stack bound. Compute it over
   the finite graph of (PC, stack depth, live return frames, known
   constant high-register code pointers), following both branch
   successors. Native tests witness the maximum of each graph. */
static int pinned(Digest digest, const char *hex) {
    const char *digits = "0123456789abcdef";
    for (unsigned i = 0; i < 32; ++i) {
        uint8_t b = digest.bytes[i];
        if (digits[b>>4] != hex[2*i] || digits[b&15] != hex[2*i+1]) return 0;
    }
    return 1;
}

/* Only for the pinned public seeds. Mark these additional instruction
   summaries as AXIOM_SEED, never as instructions checked by the CT pass. */
static unsigned neutral(const uint8_t *p, size_t n, int *rex_out, int *written) {
    Cursor c = {p,n > 15 ? 15 : (unsigned)n,0,0};
    unsigned b = take(&c,1);
    if ((b & 0xf0) == 0x40) { c.rex = b; b = take(&c,1); }
    *rex_out = c.rex;
    int field;
    switch (b) {
    case 0x91: case 0x92: case 0x93: case 0x95: case 0x96: case 0x97:
    case 0xa6: case 0xaa: case 0xab: case 0xac: break;
    case 0x04: case 0x0c: case 0x14: case 0x24: case 0x2c: case 0x3c:
    case 0xb0: case 0xb1: case 0xb2: case 0xb3: case 0xb5: case 0xb6: case 0xb7: take(&c,1); break;
    case 0x66:
        b = take(&c,1);
        if (b == 0x3b || b == 0x8b) { modrm(&c,&field); break; }
        if (b == 0xab) break;
        if (b == 0x3d || b == 0xb8) { take(&c,2); break; }
        b |= take(&c,1) << 8;
        if (b != 0x3e81 && b != 0x07c7) return 0;
        take(&c,2);
        break;
    case 0xf3:
        b = take(&c,1);
        if (b != 0xa4 && b != 0xa6) return 0;
        break;
    case 0x0f:
        b = take(&c,1);
        if (b == 0xba) {
            Arg dst = modrm(&c,&field);
            if ((field != 4 && field != 5) || dst.r < 0 || dst.r == SP) return 0;
            /* /4 tests a bit, /5 also sets it. The field is not a GPR. */
            *written = field == 4 ? NO_REG : dst.r;
            take(&c,1);
        } else if (b == 0xb7) {
            Arg src = modrm(&c,&field);
            if (src.r != MEMORY || field != DX) return 0;
            /* MOVZX into EDX: REX.B extends only the source address. */
            *rex_out = 0;
        } else if (b == 0xbe) modrm(&c,&field);
        else return 0;
        break;
    case 0x08: case 0x30: case 0x63: case 0x84: case 0x88: case 0x8a: case 0xd0: case 0xd3:
    case 0xf7: modrm(&c,&field); break;
    case 0xf6:
        modrm(&c,&field);
        if ((field & 7) < 2) take(&c,1);
        break;
    case 0x6b: case 0x80: case 0xc0: case 0xc1: case 0xc6:
        modrm(&c,&field);
        take(&c,1);
        break;
    default: return 0;
    }
    return c.n <= c.left ? c.n : 0;
}

enum { MAX_STATES=4096, MAX_SEED=2048, MAX_NEST=12 };
typedef struct { uint16_t ret, floor; } Return;
typedef struct {
    uint16_t pc, depth, level, link;
    uint16_t addr[8];
    Return frame[MAX_NEST];
} Node;
static Node queue[MAX_STATES];
static uint16_t head[MAX_SEED];

static int enqueue(Node s, uint64_t pc, size_t len, unsigned *count) {
    if (pc >= len || s.depth > 32768) return 0;
    for (unsigned j = head[pc]; j; j = queue[j].link) {
        const Node *t = &queue[j];
        if (s.depth == t->depth && s.level == t->level &&
            !memcmp(s.addr,t->addr,sizeof s.addr) &&
            !memcmp(s.frame,t->frame,s.level*sizeof(Return))) return 1;
    }
    if (*count == MAX_STATES-1) return 0;
    s.pc = (uint16_t)pc;
    s.link = head[pc];
    head[pc] = ++*count;
    queue[*count] = s;
    return 1;
}

static int graph(Image *img, Proof *out) {
    const uint8_t *p = img->data;
    size_t n = img->length;
    uint64_t base = img->rx[0].va;
    uint64_t start = img->entry - base;
    unsigned count = 0;
    memset(head,0,sizeof head);
    if (n > MAX_SEED || !enqueue((Node){0},start,n,&count)) return 0;
    for (unsigned j = 1; j <= count; ++j) {
        Node s = queue[j];
        uint64_t pc = s.pc;
        out->error_pc = base + pc;
        if (s.depth > out->peak) out->peak = s.depth;
        ++out->instructions;
        /* Linux static entry supplies zero RDX. mov dh,imm8; sub rsp,rdx */
        if (pc == start && n-pc >= 5 && p[pc] == 0xb6 && le(p+pc+2,3) == 0xd42948) {
            s.depth = (unsigned)p[pc+1] << 8;
            memset(img->mark+pc,AXIOM_SEED,5);
            if (!enqueue(s,pc+5,n,&count)) return 0;
            continue;
        }
        /* LOOP changes only RCX. Explore both outcomes without assuming a trip count. */
        if (p[pc] == 0xe2 && n-pc >= 2) {
            memset(img->mark+pc,AXIOM_SEED,2);
            if (!enqueue(s,pc+2,n,&count) ||
                !enqueue(s,pc+2+(int8_t)p[pc+1],n,&count)) return 0;
            continue;
        }
        Ins i = decode(p+pc,n-pc);
        int trusted = i.op == BAD || i.op == SYSCALL ||
                      (i.d.r == MEMORY && i.op != TEST && i.op != CMP);
        int rex = 0;
        if (i.op == BAD) i.len = neutral(p+pc,n-pc,&rex,&i.d.r);
        if (!i.len) return 0;
        memset(img->mark+pc,trusted ? AXIOM_SEED : VERIFIED,i.len);
        uint64_t next = pc+i.len;
        unsigned floor = s.level ? s.frame[s.level-1].floor : 0;
        if (i.op == BAD && (rex & 5)) memset(s.addr,0,sizeof s.addr);
        switch (i.op) {
        case PUSH: s.depth += 8; break;
        case POP:
            if (s.depth <= floor || i.d.r == SP) return 0;
            if (i.d.r >= 8) s.addr[i.d.r - 8] = 0;
            s.depth -= 8;
            break;
        case CALL: {
            uint64_t dst;
            if (s.level == MAX_NEST) return 0;
            if (i.d.r == IMMEDIATE) dst = next + i.d.val;
            else if (i.d.r >= 8 && s.addr[i.d.r - 8]) dst = s.addr[i.d.r - 8];
            else return 0;
            s.depth += 8;
            s.frame[s.level++] = (Return){next,s.depth};
            next = dst;
            break;
        }
        case RET:
            if (!s.level || s.depth != floor) return 0;
            next = s.frame[--s.level].ret;
            s.depth -= 8;
            break;
        case JMP: case JCC:
            if (i.d.r == IMMEDIATE) {
                if (i.op == JCC && !enqueue(s,next,n,&count)) return 0;
                next += i.d.val;
            } else if (i.op == JMP && i.d.r >= 8 && s.addr[i.d.r - 8]) {
                next = s.addr[i.d.r - 8];
            } else return 0;
            break;
        case SYSCALL:
            if (pc >= 3 && le(p+pc-3,3) == 0x583c6a) { ++out->paths; continue; }
            break;
        case LEAVE: return 0;
        case MOV:
            if (i.d.r == SP) return 0;
            if (i.d.r >= 8) {
                if (i.s.r == IMMEDIATE && i.s.val >= base && i.s.val < base + n)
                    s.addr[i.d.r - 8] = (uint16_t)(i.s.val - base);
                else s.addr[i.d.r - 8] = 0;
            }
            break;
        case LEA:
            if (i.d.r == SP) return 0;
            if (i.d.r >= 8) {
                if (i.s.base >= 8 && i.s.index == NO_REG && s.addr[i.s.base - 8]) {
                    uint64_t v = (uint64_t)s.addr[i.s.base - 8] + i.s.val;
                    s.addr[i.d.r - 8] = v < n ? (uint16_t)v : 0;
                } else s.addr[i.d.r - 8] = 0;
            }
            break;
        default:
            if (i.d.r == SP) return 0;
            if (i.d.r >= 8 && i.op != CMP && i.op != TEST) s.addr[i.d.r - 8] = 0;
        }
        if (!enqueue(s,next,n,&count)) return 0;
    }
    return out->paths > 0;
}

int seed_proof(Image *img, Proof *out) {
    /* bootstrap/hex/hex0.hex (257 B) and bootstrap/assembler/asm0.hex (1268 B). No other
       image can opt into these axioms via the command line or manifest. */
    if (!pinned(img->hash,"fdd5c3e4b6bafcc4e50c6daca796c0dedbe43759e9a68011cf8d39baa9cd0d81") &&
        !pinned(img->hash,"3b52c7f9f29842ca3832573356f54805b7f53a406f3e42ccd65d7887904f07d7")) return 0;
    if (!graph(img,out)) out->error = UNSUPPORTED;
    else out->error_pc = 0;
    return 1;
}
