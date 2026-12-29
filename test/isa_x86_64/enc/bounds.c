#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "elf64.h"
#include "simd.h"

#define CHECK(t) do { if (!(t)) { fprintf(stderr, "line %d: %s\n", __LINE__, #t); exit(1); } } while (0)
static uint8_t buf[512];
static XFix pool[2];
static XCode fresh(void) { return x_init(buf, sizeof buf, pool, 2); }
static void links(void) {
    for (int i = 126; i <= 129; ++i) {
        XCode c = fresh();
        XLabel end = {0};
        x_branch(&c, X_JMP, &end, 1);
        x_put(&c, 0, i);
        x_bind(&c, &end);
        CHECK(x_link(&c) == (i <= 127));
        CHECK(i <= 127 ? buf[1] == i : c.error == X_RANGE);
        c = fresh();
        XLabel start = {0};
        x_bind(&c, &start);
        x_put(&c, 0, i - 2);
        x_branch(&c, X_NE, &start, 1);
        CHECK(x_link(&c) == (i <= 128));
        CHECK(i <= 128 ? buf[i - 1] == 256 - i : c.error == X_RANGE);
    }
    XCode c = fresh();
    XLabel l = {0};
    x_branch(&c, X_CALL, &l, 0);
    x_branch(&c, X_JMP, &l, 0);
    x_bind(&c, &l);
    CHECK(x_link(&c) && c.n == 10 && !memcmp(buf, "\xe8\5\0\0\0\xe9\0\0\0\0", 10));
    x_bind(&c, &l);
    CHECK(!x_link(&c) && c.error == X_DUP);
    c = fresh();
    XLabel missing = {0};
    x_branch(&c, X_CALL, &missing, 0);
    CHECK(!x_link(&c) && c.error == X_UNBOUND);
    c = fresh();
    x_branch(&c, X_CALL, &missing, 0);
    x_branch(&c, X_E, &missing, 1);
    x_lea(&c, 64, 3, xip(&missing, 0));
    CHECK(!x_link(&c) && c.error == X_FULL);
    c = fresh();
    x_lea(&c, 64, 3, xip(&missing, INT32_MAX));
    x_simple(&c, X_NOP);
    x_bind(&c, &missing);
    CHECK(!x_link(&c) && c.error == X_RANGE);
    c = fresh();
    XLabel base = {0};
    x_bind(&c, &base);
    x_lea(&c, 64, 0, xip(&base, INT32_MIN));
    CHECK(!x_link(&c) && c.error == X_RANGE);
}
static int sample(XCode *c) {
    XLabel l = {0};
    x_imm(c, X_ADD, 64, xs(13, 9, 8, INT32_MIN), INT32_MIN);
    x_vec(c, XV_VPALIGNR, 256, 15, 14, xip(&l, 3), 17);
    x_zmem(c, X_LOADQ, 15, 0, xs(X_R13, X_R12, 4, -64));
    x_cmplt_uq(c, 1, 3, 15, 0);
    x_zmem(c, X_COMPRESSQ, 15, 1, xm(X_R8, 7));
    x_simple(c, X_RET);
    x_bind(c, &l);
    x_bytes(c, "hello", 5);
    return x_elf_finish(c);
}
static void capacity(void) {
    XCode c = x_elf_begin(buf, sizeof buf, pool, 2);
    CHECK(sample(&c));
    unsigned exact = c.n;
    uint8_t copy[sizeof buf];
    memcpy(copy, buf, exact);
    for (unsigned cap = 0; cap <= exact; cap++) {
        memset(buf, 0xa5, sizeof buf);
        c = x_elf_begin(buf, cap, pool, 2);
        CHECK(sample(&c) == (cap == exact));
        CHECK(c.n <= cap);
        if (cap == exact) CHECK(!memcmp(buf, copy, exact));
        else CHECK(c.error == X_FULL);
        for (unsigned i = cap; i < sizeof buf; ++i) CHECK(buf[i] == 0xa5);
    }
    c = x_elf_begin(buf, sizeof buf, NULL, 0);
    CHECK(!x_elf_finish(&c) && c.error == X_BAD);
}
static void invalid(void) {
#define REJECT(code, call) do { XCode c = fresh(); call; CHECK(!x_link(&c) && c.error == code); } while (0)
    REJECT(X_BAD, x_alu(&c, X_MOV, 8, X_BH, xr(X_R8), 0));
    REJECT(X_BAD, x_alu(&c, X_MOV, 8, X_SP, xr(X_CH), 1));
    REJECT(X_BAD, x_alu(&c, X_MOV, 8, X_AH, xm(X_R9, 0), 0));
    REJECT(X_BAD, x_extend(&c, 1, 64, 1, 8, xr(X_AH)));
    REJECT(X_BAD, x_extend(&c, 0, 64, 0, 32, xr(0)));
    REJECT(X_BAD, x_lea(&c, 64, 0, xr(2)));
    REJECT(X_BAD, x_lea(&c, 64, 0, xs(1, X_SP, 4, 0)));
    REJECT(X_BAD, x_lea(&c, 64, 0, xs(1, 3, 3, 0)));
    REJECT(X_BAD, x_alu(&c, X_MOV, 64, 0, xs(1, 3, 0, 0), 1));
    REJECT(X_BAD, x_imm(&c, X_MOV, 16, xr(16), 7));
    REJECT(X_RANGE, x_imm(&c, X_ADD, 64, xr(1), INT64_MAX));
    REJECT(X_RANGE, x_imm(&c, X_MOV, 64, xm(3, 0), INT64_MAX));
    REJECT(X_RANGE, x_imm(&c, X_MOV, 8, xr(3), 256));
    REJECT(X_BAD, x_shift(&c, X_ROR, 32, xr(1), 256));
    REJECT(X_BAD, x_bmi_shift(&c, X_ROL, 64, 1, xr(2), 0));
    REJECT(X_BAD, x_bmi_shift(&c, X_SHR, 16, 1, xr(2), 0));
    REJECT(X_BAD, x_bmi_shift(&c, X_SAR, 32, 1, xr(2), 16));
    REJECT(X_BAD, x_branch(&c, X_CALL, NULL, 1));
    REJECT(X_BAD, x_vec(&c, XV_VPERMD, 128, 1, 2, xr(3), 0));
    REJECT(X_BAD, x_vec(&c, XV_PADDQ, 0, 1, 2, xr(3), 0));
    REJECT(X_BAD, x_vec(&c, XV_ADDSS, 256, 1, 2, xr(3), 0));
    REJECT(X_BAD, x_vec(&c, XV_PMOVMSKB, 128, 2, 0, xm(0, 0), 0));
    REJECT(X_BAD, x_vec(&c, XV_VPMULLD, 0, 1, 1, xr(2), 0));
    REJECT(X_BAD, x_vshift(&c, XV_PSRLQ, 0, 1, 2, 1));
    REJECT(X_BAD, x_vshift(&c, XV_VPMULLD, 256, 1, 2, 0));
    REJECT(X_BAD, x_vec(&c, XV_VBROADCASTI128, 256, 1, 0, xr(2), 0));
    REJECT(X_BAD, x_vec(&c, XV_VBROADCASTI128, 128, 1, 0, xm(1, 0), 0));
    REJECT(X_BAD, x_kword(&c, X_TO_K, 8, 0, X_R15));
    REJECT(X_BAD, x_kword(&c, X_FROM_K, X_R15, 0, 8));
    REJECT(X_BAD, x_kword(&c, X_KNOTW, 1, 1, 0));
    REJECT(X_BAD, x_kword(&c, X_KXORW, 1, 8, 0));
    REJECT(X_BAD, x_zmem(&c, X_LOADQ, 1, 1, xm(0, 0)));
    REJECT(X_BAD, x_zmem(&c, X_COMPRESSQ, 1, 8, xm(0, 0)));
    REJECT(X_BAD, x_zmem(&c, X_BROADCASTQ, 16, 0, xm(0, 0)));
    REJECT(X_BAD, x_zmem(&c, X_BROADCASTQ, 1, 0, xr(0)));
    REJECT(X_BAD, x_cmplt_uq(&c, 1, 8, 0, 1));
    REJECT(X_BAD, x_cmplt_uq(&c, 1, 2, 16, 1));
    REJECT(X_BAD, x_cmplt_uq(&c, 8, 1, 0, 1));
    REJECT(X_BAD, x_bts(&c, 8, xr(0), 7));
    REJECT(X_BAD, x_bts(&c, 64, xm(X_SP, 16), 256));
    REJECT(X_BAD, x_cvtsi2ss(&c, 16, 0, xr(0)));
    REJECT(X_BAD, x_vec(&c, XV_SHA256MSG2, 128, 1, 1, xr(1), 0));
    REJECT(X_BAD, x_vec(&c, XV_PBLENDW, 0, 1, 1, xr(2), 256));
    REJECT(X_BAD, x_vec(&c, XV_PALIGNR, 0, 1, 1, xr(2), UINT32_MAX));
    REJECT(X_RANGE, x_lea(&c, 64, 0, xip(NULL, (int64_t)INT32_MAX + 1)));
    REJECT(X_RANGE, x_lea(&c, 64, 0, xip(NULL, (int64_t)INT32_MIN - 1)));
    for (int b = X_NONE; b <= X_R15; ++b) {
        REJECT(X_RANGE, x_lea(&c, 64, 0, xm(b, (int64_t)INT32_MIN - 1)));
        REJECT(X_RANGE, x_lea(&c, 64, 0, xs(b, 1, 4, (int64_t)INT32_MAX + 1)));
        REJECT(X_RANGE, x_zmem(&c, X_LOADQ, 0, 0, xm(b, INT64_MAX)));
        REJECT(X_BAD, x_lea(&c, 64, 0, xs(b, X_SP, 8, 0)));
        REJECT(X_BAD, x_lea(&c, 64, 0, xs(b, X_R12, 16, 0)));
    }
    for (int w = 8; w <= 32; w *= 2) {
        REJECT(X_RANGE, x_imm(&c, X_ADD, w, xr(0), -(INT64_C(1) << (w-1)) - 1));
        REJECT(X_RANGE, x_imm(&c, X_MOV, w, xr(0), INT64_C(1) << w));
    }
#undef REJECT
}
int main(void) {
    links(); capacity(); invalid();
    puts("bounds, fixup limits, invalid encodings: passed");
}
