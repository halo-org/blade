#include "ir.h"
#include "internal.h"

Observation expected[INPUTS];
unsigned witness;
static bool visited[NF];
static CFG cfg[NF];

static void relation(Site s, Word x, Word y) {
    if (s.relation == DIFFERENT && y < x) { Word tmp = x; x = y; y = tmp; }
    require_order(s.node, "spec", x, y, s.relation == BELOW || s.relation == DIFFERENT);
    if (s.relation == EQUAL) require_order(s.node, "spec", y, x, false);
}

/* Simultaneous phi assignments, exact scalar states and a bounded, private
   array store. Inputs outside the enumerated domain cannot reach this MIR:
   the ELF entry stub rejects them before calling the compiled function. */
static Word execute(int f, Word arg[3], unsigned depth) {
    Function *meta = &function[f];
    Fn *fn = &mir.fn[f];
    Observation *out = &expected[witness];
    if (depth >= 64) reject(meta->name, "recursion.limit", depth, 64);
    visited[f] = true;
    Word v[NV] = {0}, phi[NV];
    int b = 0, prev = 0;
    unsigned start = out->steps;
    for (;;) {
        int which = cfg[f].pred[b][0] != prev;
        EACH_INS(fn, b, j) {
            int id = ID(fn, b, j);
            Ins i = fn->ins[id];
            if (i.op != PHI) break;
            phi[id] = v[i.v[which]];
        }
        int next = -1;
        EACH_INS(fn, b, j) {
            int id = ID(fn, b, j);
            Ins i = fn->ins[id];
            Site s = meta->site[id];
            Word x = v[i.v[0]], y = v[i.v[1]], z = v[i.v[2]];
            Word max = s.type == U8 ? UINT8_MAX : UINT64_MAX;
            if (++out->steps - start > meta->fuel || out->steps > MAX_STEPS)
                reject(s.node, "steps", out->steps - start, meta->fuel);
            switch (i.op) {
            case ARG: v[id] = arg[i.k]; break;
            case PHI: v[id] = phi[id]; break;
            case LIT: v[id] = i.k; break;
            case COPY:
                if (s.relation) relation(s, v[s.left], v[s.right]);
                v[id] = x;
                break;
            case ADD:
                require_order(s.node, "overflow.add", x, max - y, false);
                v[id] = x + y;
                break;
            case SUB:
                require_order(s.node, "overflow.sub", y, x, false);
                v[id] = x - y;
                break;
            case MUL:
                require_order(s.node, "overflow.mul", x, y ? max / y : max, false);
                v[id] = x * y;
                break;
            case XOR: v[id] = x ^ y; break;
            case BOUNDS: require_order(s.node, "bounds", x, y, true); break;
            case LOAD64: case STORE64: {
                int len = extent(meta->site[i.v[0]].type);
                if (len <= 0 || x % 8 || x / 8 + len > (Word)cells)
                    reject(s.node, "region", x, cells);
                require_order(s.node, "bounds", y, len, true);
                Word *word = &out->words[x/8 + y];
                if (i.op == STORE64) *word = z;
                else v[id] = *word;
                break;
            }
            case CALL: v[id] = execute(i.k, (Word[]){x,y,z}, depth+1); break;
            case JMP: next = i.k; break;
            case BLT: next = succ(i, x >= y); break;
            case BEQ: next = succ(i, x != y); break;
            case RET: return x;
            default: reject(s.node, "unsupported.mir", i.op, 0);
            }
        }
        if (next < 0) reject(meta->node, "unterminated.block", b, 0);
        prev = b;
        b = next;
    }
}

void verify(void) {
    for (int f = 0; f < mir.n; f++) if (!inspect(&mir.fn[f], &cfg[f], mir.n))
        reject(function[f].node, "invalid.ssa", f, 0);
    for (witness = 0; witness < (unsigned)domain; witness++) {
        expected[witness].result = execute(0, (Word[]){witness,0,0}, 0);
        require_order(function[0].name, "exit.range", expected[witness].result, 255, false);
    }
    for (int f = 0; f < mir.n; f++) if (!visited[f])
        reject(function[f].name, "unreachable.function", f, 0);
}
