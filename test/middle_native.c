/* Execute the actual Blade frontend and middle-end bodies with the same
   bounds-checked native adapter. No type/SSA/VC rules live in this shim. */
#define v_Fact(...) ((v_Fact){__VA_ARGS__})
#define v_Inst(...) ((v_Inst){__VA_ARGS__})
#define v_VC(...) ((v_VC){__VA_ARGS__})
#define v_u8(x) ((u8)(x))
#define v_u16(x) ((v_u16)(x))
#define v_u32(x) ((u32)(x))
#define v_u64(x) ((u64)(x))
#define main frontend_main
#include "frontend_native.c"
#undef main

enum { CAP = 8192 };
static v_Token tokens[CAP];
static v_Node nodes[CAP];
static v_Fact facts[CAP];
static v_Inst code[CAP];
static v_VC goals[CAP];
static u64 values[2 * CAP];

/* Independent exhaustive oracle for all 8-bit checked arithmetic pairs. */
static unsigned arithmetic(void) {
    unsigned cases = 0;
    for (int signedness = 0; signedness <= 1; ++signedness) {
        unsigned t = signedness ? 6 : 2;
        int lo = signedness ? -128 : 0, hi = signedness ? 127 : 255;
        for (int a = lo; a <= hi; ++a) for (int b = lo; b <= hi; ++b) {
            u8 x = (u8)a, y = (u8)b;
            for (unsigned op = 3; op <= 9; ++op) {
                bool bad = false;
                int z = 0;
                switch (op) {
                    case 3: z = a + b; break;
                    case 4: z = a - b; break;
                    case 5: z = a * b; break;
                    case 6: case 7:
                        bad = !b || (a == -128 && b == -1);
                        if (!bad) z = op == 6 ? a / b : a % b;
                        break;
                    case 8: case 9:
                        bad = y >= 8 || (op == 8 && a < 0);
                        if (!bad) z = op == 8 ? a << y : a >> y;
                        break;
                }
                bad |= z < lo || z > hi;
                ++cases;
                assert(v_unsafe(op, t, x, y) == bad);
                if (!bad) assert(v_calculate(op, t, x, y) == (u8)z);
            }
        }
    }
    return cases;
}

int main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1], "arithmetic")) {
        printf("%u\n", arithmetic());
        return 0;
    }
    if (argc == 3) return frontend_main(argc, argv);
    size_t n = fread(input, 1, sizeof input, stdin);
    assert(feof(stdin) && n > 0);
    Slice_u8 src = {input, n};
    Slice_v_Token ts = {tokens, CAP};
    Slice_v_Node ns = {nodes, CAP};
    ts.len = v_lex(src, ts);
    ns.len = v_parse(ts, ns);
    assert(ts.len && ns.len);
    Slice_v_Fact info = {facts, ns.len};
    assert(!v_check(src, ns, (Slice_v_Fact){facts, ns.len-1}));
    if (!v_check(src, ns, info)) return 1;
    u32 fn = 0;
    for (u32 i = 0; i < ns.len; ++i) if (nodes[i].v_kind == 30) fn = i;
    if (!fn) return 0;
    Slice_v_Inst ir = {code, CAP};
    Slice_v_VC out = {goals, CAP};
    Slice_u64 scratch = {values, 2*CAP};
    assert(!v_lower(ns, info, fn, (Slice_v_Inst){code, 2}));
    u32 end = v_lower(ns, info, fn, ir);
    assert(end > 1 && end <= CAP);
    u32 stop = v_vcgen(ir, end, out);
    assert(stop > 0 && stop <= CAP);
    assert(!v_vcgen(ir, end, (Slice_v_VC){goals, stop-1}));
    for (u32 pc = 1; pc < end; ++pc) {
        v_Inst r = code[pc];
        printf("I %u %u %u %u %u %u\n", pc, r.v_op, r.v_ty, r.v_aux, r.v_a, r.v_b);
    }
    for (u32 i = 1; i < stop; ++i) {
        v_VC v = goals[i];
        assert(v.v_path && v.v_path <= v.v_site && v.v_site < end && code[v.v_path].v_op == 23);
        printf("V %u %u %u %u %u\n", v.v_kind, v.v_site, v.v_path, v.v_a, v.v_b);
    }
    u32 bug = v_boundary(ir, end, scratch, 1000);
    if (bug) {
        assert(v_replay(ir, end, scratch, 1000, values[0], values[end]) == bug);
        unsigned goal = 0;
        for (u32 i = 1; i < stop; ++i) goal |= goals[i].v_site == bug;
        assert(goal);
    }
    printf("B %u\n", bug);
}
