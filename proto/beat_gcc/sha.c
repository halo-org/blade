#include "emit.h"
#include "constants.h"

static void bswap(int width, int r) {
    if (width == 64) x_put(&code, 0x48, 1);
    x_put(&code, 0x0f, 1);
    x_put(&code, 0xc8 + r, 1);
}

static void pad(void) {
    /* The mmap base is page-aligned. Round up end + 1 + length field.
     * Both callers reserve 128 extra bytes for at most two tail blocks. */
    mov(BP, DX);
    mov(R8, DI);
    mov(AX, SI);
    alu(X_SUB, AX, DI);
    x_shift(&code, X_SHL, 64, xr(AX), 3);
    bswap(64, AX);
    lea(DI, xm(SI, 1));
    x_imm(&code, X_MOV, 8, xm(SI, 0), 0x80);
    add(SI, 72);
    x_imm(&code, X_AND, 64, xr(SI), -64);
    store(xm(SI, -8), AX);
    lea(CX, xm(SI, -8));
    alu(X_SUB, CX, DI);
    clear(AX);
    x_put(&code, 0xaaf3, 2); /* rep stosb */
    mov(DI, R8);
}

static void op(int kind, int dst, int src) {
    x_alu(&code, kind, 32, dst, xr(src), 0);
}
static void load32(int dst, int base, int offset) {
    x_alu(&code, X_MOV, 32, dst, xm(base, offset), 0);
}
static void put32(int base, int offset, int src) {
    x_alu(&code, X_MOV, 32, src, xm(base, offset), 1);
}
static void add32(int dst, int base, int offset) {
    x_alu(&code, X_ADD, 32, dst, xm(base, offset), 0);
}
static void ror(int dst, int n) { x_shift(&code, X_ROR, 32, xr(dst), n); }

static void small_sigma(int dst, int offset, int u, int v, int shift) {
    load32(CX, SI, offset);
    op(X_MOV, dst, CX);
    ror(dst, v - u);
    op(X_XOR, dst, CX);
    ror(dst, u);
    x_shift(&code, X_SHR, 32, xr(CX), shift);
    op(X_XOR, dst, CX);
}

static void big_sigma(int dst, int src, int u, int v, int w) {
    op(X_MOV, dst, src);
    op(X_MOV, CX, src);
    op(X_MOV, DX, src);
    ror(dst, u);
    ror(CX, v);
    ror(DX, w);
    op(X_XOR, dst, CX);
    op(X_XOR, dst, DX);
}

static int state(int round, int lane) { return R8 + ((lane + 8 - round) & 7); }

/* Eight rounds return a..h to their original physical registers. No
 * round spills state or moves a state word to implement rotation. */
static void round8(void) {
    for (int i = 0; i < 8; i++) {
        int a = state(i, 0), b = state(i, 1), c = state(i, 2), d = state(i, 3);
        int e = state(i, 4), f = state(i, 5), g = state(i, 6), h = state(i, 7);
        big_sigma(AX, e, 6, 11, 25);
        op(X_MOV, BX, f);
        op(X_XOR, BX, g);
        op(X_AND, BX, e);
        op(X_XOR, BX, g);
        add32(h, SI, 4 * i);
        add32(h, DI, 4 * i);
        op(X_ADD, AX, BX);
        op(X_ADD, h, AX);
        op(X_ADD, d, h);
        big_sigma(AX, a, 2, 13, 22);
        op(X_MOV, BX, a);
        op(X_MOV, CX, a);
        op(X_AND, BX, b);
        op(X_XOR, CX, b);
        op(X_AND, CX, c);
        op(X_OR, BX, CX);
        op(X_ADD, AX, BX);
        op(X_ADD, h, AX);
    }
}

static void scalar(XLabel *constants) {
    XLabel *block = label(), *schedule = label(), *rounds = label();
    for (int i = 0; i < 8; i++) x_imm(&code, X_MOV, 32, xm(BP, i * 4), initial[i]);
    add(SP, -272); /* W[64], next input, end */
    store(xm(SP, 264), SI);
    bind(block);
    mov(SI, SP);
    for (int i = 0; i < 16; i++) {
        load32(AX, DI, 4 * i);
        bswap(32, AX);
        put32(SI, 4 * i, AX);
    }
    add(SI, 64);
    add(DI, 64);
    store(xm(SP, 256), DI);
    lea(BX, xm(SP, 256));
    /* Keep W[t-2] on two independent dependency chains instead of
     * reloading a word immediately after storing it. */
    load32(R8, SI, -8);
    load32(R9, SI, -4);
    bind(schedule);
    for (int i = 0; i < 8; i++) {
        int y = R8 + (i & 1);
        small_sigma(AX, 4 * i - 60, 7, 18, 3);
        add32(AX, SI, 4 * i - 64);
        add32(AX, SI, 4 * i - 28);
        op(X_MOV, DX, y);
        ror(DX, 2);
        op(X_XOR, DX, y);
        ror(DX, 17);
        x_shift(&code, X_SHR, 32, xr(y), 10);
        op(X_XOR, y, DX);
        op(X_ADD, y, AX);
        put32(SI, 4 * i, y);
    }
    add(SI, 32);
    cmp(SI, BX);
    jump(X_NE, schedule);
    for (int i = 0; i < 8; i++) load32(R8 + i, BP, i * 4);
    lea(DI, xip(constants, 0));
    mov(SI, SP);
    bind(rounds);
    round8();
    add(DI, 32);
    add(SI, 32);
    lea(BX, xm(SP, 256));
    cmp(SI, BX);
    jump(X_NE, rounds);
    for (int i = 0; i < 8; i++) x_alu(&code, X_ADD, 32, R8 + i, xm(BP, i * 4), 1);
    load(DI, xm(SP, 256));
    x_alu(&code, X_CMP, 64, DI, xm(SP, 264), 0);
    jump(X_B, block);
    add(SP, 272);
    for (int i = 0; i < 8; i++) {
        load32(AX, BP, i * 4);
        bswap(32, AX);
        put32(BP, i * 4, AX);
    }
    ret();
}

/* SHA-NI: four rolling message vectors. The only branches and memory
 * addresses in either compression path depend on public block counts. */
static void vec(unsigned opcode, int dst, XRM src) {
    x_form(&code, opcode, 128, dst, 128, src, -1, 0, 0);
}

static void group(int n) {
    int i = n % 4;
    int w = 3 + i;
    if (n < 4) {
        vec(0x96f, w, xm(DI, 16 * i)); /* movdqu */
        vec(0x600, w, xr(7));          /* pshufb to big endian */
    } else {
        vec(0x2cc, w, xr(3 + (i + 1) % 4)); /* sha256msg1 */
        vec(0x56f, 10, xr(3 + (i + 3) % 4));
        x_form(&code, 0x70f, 128, 10, 128, xr(3 + (i + 2) % 4), -1, 4, 1);
        vec(0x5fe, w, xr(10));
        vec(0x2cd, w, xr(3 + (i + 3) % 4)); /* sha256msg2 */
    }
    vec(0x56f, 0, xr(w));
    vec(0x5fe, 0, xm(BX, 16 * n - 128));
    vec(0x2cb, 2, xr(1)); /* sha256rnds2 consumes xmm0[1:0] */
    x_form(&code, 0x570, 128, 0, 128, xr(0), -1, 14, 1);
    vec(0x2cb, 1, xr(2));
}

static void accelerated(XLabel *constants) {
    XLabel *block = label();
    vec(0x56f, 1, xip(constants, 256)); /* low to high F E B A */
    vec(0x56f, 2, xip(constants, 272)); /* low to high H G D C */
    vec(0x56f, 7, xip(constants, 288));
    bind(block);
    vec(0x56f, 8, xr(1));
    vec(0x56f, 9, xr(2));
    lea(BX, xip(constants, 128));
    for (int i = 0; i < 16; i++) group(i);
    vec(0x5fe, 1, xr(8));
    vec(0x5fe, 2, xr(9));
    add(DI, 64);
    cmp(DI, SI);
    jump(X_B, block);
    add(SP, -32);
    vec(0x97f, 1, xm(SP, 0));
    vec(0x97f, 2, xm(SP, 16));
    const int slot[] = {3, 2, 7, 6, 1, 0, 5, 4};
    for (int i = 0; i < 8; i++) {
        load32(AX, SP, 4 * slot[i]);
        bswap(32, AX);
        put32(BP, 4 * i, AX);
    }
    add(SP, 32);
    ret();
}

void emit_sha(int portable) {
    XLabel *constants = label(), *fallback = label();
    pad();
    if (!portable) {
        clear(AX);
        x_put(&code, 0xa20f, 2); /* cpuid */
        x_imm(&code, X_CMP, 32, xr(AX), 7);
        jump(X_B, fallback);
        imm(AX, 1);
        x_put(&code, 0xa20f, 2);
        x_imm(&code, X_TEST, 32, xr(CX), 1 << 9); /* SSSE3 */
        jump(X_E, fallback);
        imm(AX, 7);
        clear(CX);
        x_put(&code, 0xa20f, 2);
        x_imm(&code, X_TEST, 32, xr(BX), 1 << 29); /* SHA */
        jump(X_E, fallback);
        accelerated(constants);
    }
    bind(fallback);
    scalar(constants);
    while (code.n % 16 && !code.error) x_put(&code, 0, 1);
    bind(constants);
    for (int i = 0; i < 64; i++) x_put(&code, k[i], 4);
    if (!portable) {
        const int order[] = {5, 4, 1, 0, 7, 6, 3, 2};
        for (int i = 0; i < 8; i++) x_put(&code, initial[order[i]], 4);
        for (int i = 0; i < 16; i++) x_put(&code, i ^ 3, 1);
    }
}
