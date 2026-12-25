#define _POSIX_C_SOURCE 200809L
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "elf64.h"
#include "simd.h"

#define COUNT(a) (sizeof(a) / sizeof *(a))
#define CHECK(t) do { if (!(t)) { fprintf(stderr, "line %d: %s\n", __LINE__, #t); exit(1); } } while (0)
static uint8_t data[1024 * 1024];
static XFix fix[100];
static XCode c;
static struct { uint32_t pos; char text[120]; } forms[32768];
static unsigned nforms, nops;
static char names[512][24];

static void expect(const char *fmt, ...) {
    CHECK(!c.error && nforms < COUNT(forms));
    char *s = forms[nforms].text;
    forms[nforms++].pos = c.n;
    va_list ap;
    va_start(ap, fmt);
    int len = vsnprintf(s, sizeof forms[0].text, fmt, ap);
    va_end(ap);
    CHECK(len > 0 && (unsigned)len < sizeof forms[0].text);
    for (int i = 0; i < len; ++i) s[i] = tolower((unsigned char)s[i]);
    char name[24];
    CHECK(sscanf(s, "%23s", name) == 1);
    if (!strcmp(name, "movabs")) strcpy(name, "mov");
    for (unsigned i = 0; i < nops; ++i) if (!strcmp(names[i], name)) return;
    CHECK(nops < COUNT(names));
    strcpy(names[nops++], name);
}

/* Add section metadata only to the disassembler fixture: objdump -d needs
   a named executable section. Production binaries have no section table. */
static void disassemble(void) {
    CHECK(x_elf_finish(&c));
    unsigned end = c.n;
    x_bytes(&c, "\0.text\0.shstrtab", 17);
    while (c.n % 8) x_put(&c, 0, 1);
    unsigned sh = c.n;
    x_le(data + 40, sh, 8);
    x_le(data + 58, 64, 2); x_le(data + 60, 3, 2); x_le(data + 62, 2, 2);
    x_put(&c, 0, 64);
    x_put(&c, 1, 4); x_put(&c, 1, 4); x_put(&c, 6, 8);
    x_put(&c, X_ELF_BASE + X_ELF_HEAD, 8); x_put(&c, X_ELF_HEAD, 8);
    x_put(&c, end - X_ELF_HEAD, 8); x_put(&c, 0, 8); x_put(&c, 1, 8); x_put(&c, 0, 8);
    x_put(&c, 7, 4); x_put(&c, 3, 4); x_put(&c, 0, 16);
    x_put(&c, end, 8); x_put(&c, 17, 8); x_put(&c, 0, 8); x_put(&c, 1, 8); x_put(&c, 0, 8);
    CHECK(!c.error);
    FILE *f = fopen("forms.elf", "wb");
    CHECK(f && fwrite(data, 1, c.n, f) == c.n && !fclose(f));
    FILE *p = popen("LC_ALL=C objdump -d -M intel --no-show-raw-insn forms.elf", "r");
    CHECK(p);
    char line[512];
    unsigned matched = 0, mismatches = 0, pc;
    while (fgets(line, sizeof line, p)) {
        int skip = 0;
        if (sscanf(line, "%x: %n", &pc, &skip) != 1 || !skip) continue;
        CHECK(matched < nforms);
        char *s = line + skip, *dst = s;
        for (char *a = s; *a && *a != '#' && *a != '<'; ++a) {
            if (!isspace((unsigned char)*a)) *dst++ = tolower((unsigned char)*a);
        }
        *dst = 0;
        char *expected = forms[matched].text;
        dst = expected;
        for (char *a = expected; *a; ++a) if (*a != ' ') *dst++ = *a;
        *dst = 0;
        if (pc != X_ELF_BASE + forms[matched].pos || strcmp(s, expected)) {
            if (++mismatches < 20) fprintf(stderr, "%x: %s != %s\n", pc, s, expected);
        }
        ++matched;
    }
    CHECK(!pclose(p));
    CHECK(matched == nforms && !mismatches);
    printf("objdump -d: %u forms, instructions_supported=%u\n", matched, nops);
}

static const char *const gp[][20] = {
    {"al","cl","dl","bl","spl","bpl","sil","dil","r8b","r9b","r10b","r11b","r12b","r13b","r14b","r15b","ah","ch","dh","bh"},
    {"ax","cx","dx","bx","sp","bp","si","di","r8w","r9w","r10w","r11w","r12w","r13w","r14w","r15w"},
    {"eax","ecx","edx","ebx","esp","ebp","esi","edi","r8d","r9d","r10d","r11d","r12d","r13d","r14d","r15d"},
    {"rax","rcx","rdx","rbx","rsp","rbp","rsi","rdi","r8","r9","r10","r11","r12","r13","r14","r15"}
};
static const char *const size[] = {"byte", "word", "dword", "qword"};
static void scalar(void) {
    const char *alu[] = {"add","or","adc","sbb","and","sub","xor","cmp","mov","test","xchg"};
    const char *unary[] = {"inc","dec","not","neg","mul","imul","div","idiv"};
    const char *shift[] = {"rol","ror","rcl","rcr","shl","shr",NULL,"sar"};
    for (int k = 0; k < 4; ++k) {
        int w = 8 << k, n = k ? 16 : 20;
        for (int r = 0; r < n; ++r) {
            expect("mov %s,0x42", gp[k][r]); x_imm(&c, X_MOV, w, xr(r), 0x42);
            for (int s = 0; s < n; ++s) {
                if ((s >= 16 && r >= 4 && r < 16) || (r >= 16 && s >= 4 && s < 16)) continue;
                expect("mov %s,%s", gp[k][r], gp[k][s]); x_alu(&c, X_MOV, w, r, xr(s), 0);
            }
        }
        XRM m = xs(12, 9, 4, -128);
        const char *a = "[r12+r9*4-0x80]";
        for (int op = 0; op <= X_XCHG; ++op) {
            if (op <= X_MOV) {
                expect("%s %s,%s ptr %s", alu[op], gp[k][10], size[k], a);
                x_alu(&c, op, w, 10, m, 0);
            }
            expect("%s %s ptr %s,%s", alu[op], size[k], a, gp[k][14]);
            x_alu(&c, op, w, 14, m, 1);
            if (op != X_XCHG) {
                expect("%s %s ptr %s,0x42", alu[op], size[k], a);
                x_imm(&c, op, w, m, 0x42);
                if (k) {
                    expect("%s %s,0x4321", alu[op], gp[k][15]);
                    x_imm(&c, op, w, xr(15), 0x4321);
                }
            }
        }
        for (int op = 0; op <= X_IDIV; ++op) {
            expect("%s %s", unary[op], gp[k][5]); x_unary(&c, op, w, xr(5));
            expect("%s %s ptr %s", unary[op], size[k], a); x_unary(&c, op, w, m);
        }
        for (int op = 0; op <= X_SAR; ++op) if (shift[op]) {
            expect("%s %s,cl", shift[op], gp[k][11]); x_shift(&c, op, w, xr(11), X_CL);
            expect("%s %s,1", shift[op], gp[k][1]); x_shift(&c, op, w, xr(1), 1);
            expect("%s %s ptr %s,0x17", shift[op], size[k], a); x_shift(&c, op, w, m, 23);
        }
        if (!k) continue;
        for (int from = 0; from < k; ++from) for (int sign = from == 2; sign <= 1; ++sign) {
            const char *op = from == 2 ? "movsxd" : sign ? "movsx" : "movzx";
            expect("%s %s,%s", op, gp[k][13], gp[from][6]);
            x_extend(&c, sign, w, 13, 8 << from, xr(6));
            expect("%s %s,%s ptr %s", op, gp[k][4], size[from], a);
            x_extend(&c, sign, w, 4, 8 << from, m);
        }
        expect("lea %s,%s", gp[k][8], a); x_lea(&c, w, 8, m);
        expect("imul %s,%s", gp[k][12], gp[k][2]); x_imul(&c, w, 12, xr(2));
        expect("imul %s,%s,0x5", gp[k][12], gp[k][2]); x_imuli(&c, w, 12, xr(2), 5);
        expect("imul %s,%s ptr %s,0x100", gp[k][15], size[k], a); x_imuli(&c, w, 15, m, 256);
    }
    expect("movabs r9,0x1234567887654321"); x_imm(&c, X_MOV, 64, xr(9), 0x1234567887654321);
    expect("movzx eax,bh"); x_extend(&c, 0, 32, 0, 8, xr(X_BH));
    expect("add rax,0xffffffffffffff80"); x_imm(&c, X_ADD, 64, xr(0), -128);
    expect("test rax,0xffffffff80000000"); x_imm(&c, X_TEST, 64, xr(0), INT32_MIN);
}
static void addressing(void) {
    for (int b = 0; b < 16; ++b) {
        const char *d = (b == 5 || b == 13) ? "+0x0" : "";
        expect("mov r9,qword ptr [%s%s]", gp[3][b], d);
        x_alu(&c, X_MOV, 64, 9, xm(b, 0), 0);
        for (int i = 0; i < 16; ++i) if (i != X_SP) for (int s = 1; s <= 8; s *= 2) {
            expect("lea r14,[%s+%s*%d+0x81]", gp[3][b], gp[3][i], s);
            x_lea(&c, 64, 14, xs(b, i, s, 129));
        }
    }
    expect("lea r12,[r12*2-0x80000000]"); x_lea(&c, 64, 12, xs(X_NONE, 12, 2, INT32_MIN));
    expect("mov r10d,dword ptr ds:0x7fffffff"); x_alu(&c, X_MOV, 32, 10, xm(X_NONE, INT32_MAX), 0);
    expect("lea r8,[rip+0x7f]"); x_lea(&c, 64, 8, xip(NULL, 127));
    XLabel l = {0};
    expect("add dword ptr [rip+0x12],0x12"); x_imm(&c, X_ADD, 32, xip(&l, 18), 18);
    x_bind(&c, &l);
    CHECK(x_link(&c));
    expect("lea r12,[rip+0xfffffffffffffff9]"); x_lea(&c, 64, 12, xip(&l, 0));
}
static void branches(void) {
    const char *suffix[] = {"o","no","b","ae","e","ne","be","a","s","ns","p","np","l","ge","le","g","mp"};
    for (int cc = 0; cc <= X_JMP; ++cc) {
        XLabel a = {0}, b = {0};
        x_bind(&c, &a);
        int above = X_ELF_BASE + c.n + 2 + (cc == X_JMP ? 5 : 6);
        expect("j%s 0x%x", suffix[cc], above); x_branch(&c, cc, &b, 1);
        expect("j%s 0x%x", suffix[cc], X_ELF_BASE + a.pos); x_branch(&c, cc, &a, 0);
        x_bind(&c, &b);
        CHECK(x_link(&c));
        if (cc == X_JMP) continue;
        expect("set%s sil", suffix[cc]); x_set(&c, cc, xr(6));
        expect("set%s byte ptr [r12]", suffix[cc]); x_set(&c, cc, xm(12, 0));
        for (int k = 1; k < 4; ++k) {
            expect("cmov%s %s,%s", suffix[cc], gp[k][13], gp[k][15]);
            x_cmov(&c, cc, 8 << k, 13, xr(15));
        }
    }
    XLabel a = {0};
    x_bind(&c, &a);
    expect("call 0x%x", X_ELF_BASE + a.pos); x_branch(&c, X_CALL, &a, 0);
    for (int j = 0; j <= 1; ++j) {
        const char *op = j ? "call" : "jmp";
        expect("%s r12", op); x_indirect(&c, X_JMP + j, xr(12));
        expect("%s qword ptr [r13+0x0]", op); x_indirect(&c, X_JMP + j, xm(13, 0));
        op = j ? "pop" : "push";
        for (int k = 1; k < 4; k += 2) {
            expect("%s %s", op, gp[k][8]); x_stack(&c, j, 8 << k, xr(8));
            expect("%s %s ptr [rsp]", op, size[k]); x_stack(&c, j, 8 << k, xm(4, 0));
        }
    }
    expect("push 0x7f"); x_pushi(&c, 127);
    expect("push 0x80"); x_pushi(&c, 128);
#define SIMPLE(op) expect(#op); x_simple(&c, X_##op)
    SIMPLE(RET); SIMPLE(LEAVE); SIMPLE(SYSCALL); SIMPLE(NOP); SIMPLE(UD2);
    SIMPLE(CLC); SIMPLE(STC); SIMPLE(CBW); SIMPLE(CWDE); SIMPLE(CDQE);
    SIMPLE(CWD); SIMPLE(CDQ); SIMPLE(CQO); SIMPLE(VZEROUPPER);
#undef SIMPLE
}
static void simd(void) {
#define OP(n) {#n, XV_##n}
#define MOV(n) OP(n), {#n, XV_##n##_ST}
    static const struct { const char *name; enum XVec op; } vec[] = {
        MOV(MOVUPS), MOV(MOVAPS), MOV(MOVUPD), MOV(MOVAPD), MOV(MOVDQA), MOV(MOVDQU),
        OP(ADDPS), OP(SUBPS), OP(MULPS), OP(DIVPS), OP(ADDPD), OP(SUBPD), OP(MULPD), OP(DIVPD),
        OP(ADDSS), OP(SUBSS), OP(MULSS), OP(DIVSS), OP(ADDSD), OP(SUBSD), OP(MULSD), OP(DIVSD),
        OP(MINPS), OP(MAXPS), OP(MINPD), OP(MAXPD), OP(SQRTPS), OP(SQRTPD), OP(ANDPS), OP(ORPS),
        OP(XORPS), OP(ANDNPS), OP(ANDPD), OP(ORPD), OP(XORPD), OP(ANDNPD), OP(MOVMSKPS), OP(MOVMSKPD),
        OP(SHUFPS), OP(SHUFPD), OP(PSHUFD), OP(PSHUFHW), OP(PSHUFLW), OP(PAND), OP(PANDN), OP(POR), OP(PXOR),
        OP(PADDB), OP(PADDW), OP(PADDD), OP(PADDQ), OP(PSUBB), OP(PSUBW), OP(PSUBD), OP(PSUBQ),
        OP(PADDSB), OP(PADDSW), OP(PADDUSB), OP(PADDUSW), OP(PSUBSB), OP(PSUBSW), OP(PSUBUSB), OP(PSUBUSW),
        OP(PCMPEQB), OP(PCMPEQW), OP(PCMPEQD), OP(PMOVMSKB), OP(PCMPGTB), OP(PCMPGTW), OP(PCMPGTD),
        OP(PMADDWD), OP(PMULUDQ), OP(PMULLW), OP(PMULHW), OP(PMULHUW), OP(PACKSSWB), OP(PACKSSDW),
        OP(PACKUSWB), OP(PUNPCKLBW), OP(PUNPCKLWD), OP(PUNPCKLDQ), OP(PUNPCKLQDQ), OP(PUNPCKHBW),
        OP(PUNPCKHWD), OP(PUNPCKHDQ), OP(PUNPCKHQDQ), OP(PSRLW), OP(PSRLD), OP(PSRLQ), OP(PSRAW),
        OP(PSRAD), OP(PSLLW), OP(PSLLD), OP(PSLLQ), OP(VPMULLD), OP(VPCMPEQQ), OP(VPCMPGTQ),
        OP(VPSHUFB), OP(VPSLLVD), OP(VPSRLVD), OP(VPSRAVD), OP(VPALIGNR), OP(VPBROADCASTB),
        OP(VPBROADCASTW), OP(VPBROADCASTD), OP(VPBROADCASTQ), OP(VPERMD), OP(VPERM2I128),
        OP(VEXTRACTI128), OP(VINSERTI128)
    };
#undef MOV
#undef OP
    for (int vl = 0; vl <= 256; vl += 128) {
        const char *reg = vl == 256 ? "ymm" : "xmm";
        for (unsigned j = 0; j < COUNT(vec); ++j) {
            int op = vec[j].op;
            const char *s = vec[j].name;
            if ((!vl && s[0] == 'V') || ((op & XV_128) && vl == 256) || ((op & XV_256) && vl != 256)) continue;
            int mask = strstr(s, "MSK") != NULL, two = op & XV_TWO;
            int store = (j < 12 && j % 2) || op == XV_VEXTRACTI128;
            int shift = !strncmp(s, "PSR", 3) || !strncmp(s, "PSL", 3);
            int narrow = shift || !strncmp(s, "VPBROADCAST", 11) || op == XV_VINSERTI128 || op == XV_VEXTRACTI128;
            const char *sz = narrow || vl != 256 ? "xmmword" : "ymmword";
            if (op == XV_VPBROADCASTB) sz = "byte";
            if (op == XV_VPBROADCASTW) sz = "word";
            if (op == XV_VPBROADCASTD || ((op & XV_128) && s[4] == 'S')) sz = "dword";
            if (op == XV_VPBROADCASTQ || ((op & XV_128) && s[4] == 'D')) sz = "qword";
            const char *prefix = vl && s[0] != 'V' ? "v" : "";
            const char *tail = op & XV_IMM ? ",0x11" : "";
            for (int mem = 0; mem <= !mask; ++mem) {
                char rm[64], dst[32];
                if (mem) snprintf(rm, sizeof rm, "%s ptr [r12+r10*8-0x20]", sz);
                else snprintf(rm, sizeof rm, "%s3", narrow ? "xmm" : reg);
                if (mask) strcpy(dst, "r9d");
                else snprintf(dst, sizeof dst, "%s9", reg);
                if (store) expect("%s%s %s,%s%s", prefix, s, rm, dst, tail);
                else if (two || !vl) expect("%s%s %s,%s%s", prefix, s, dst, rm, tail);
                else expect("%s%s %s,%s14,%s%s", prefix, s, dst, reg, rm, tail);
                x_vec(&c, op, vl, 9, two ? 0 : vl ? 14 : 9, mem ? xs(12, 10, 8, -32) : xr(3), *tail ? 17 : 0);
            }
            if (shift) {
                if (vl) expect("v%s %s9,%s12,0x7", s, reg, reg);
                else expect("%s xmm9,0x7", s);
                x_vshift(&c, op, vl, 9, vl ? 12 : 9, 7);
            }
        }
    }
    for (int vex = 0; vex < 2; ++vex) for (int k = 2; k <= 3; ++k) {
        const char *prefix = vex ? "v" : "", *suffix = k == 2 ? "d" : "q";
        expect("%smov%s xmm13,%s", prefix, suffix, gp[k][12]); x_movd(&c, vex, 8 << k, 13, xr(12), 0);
        expect("%smov%s %s,xmm13", prefix, suffix, gp[k][12]); x_movd(&c, vex, 8 << k, 13, xr(12), 1);
        expect("%smov%s xmm13,%s ptr [rbx]", prefix, suffix, size[k]); x_movd(&c, vex, 8 << k, 13, xm(3, 0), 0);
        expect("%smov%s %s ptr [rbx],xmm13", prefix, suffix, size[k]); x_movd(&c, vex, 8 << k, 13, xm(3, 0), 1);
    }
}

int main(void) {
    c = x_elf_begin(data, sizeof data, fix, COUNT(fix));
    scalar(); addressing(); branches(); simd();
    disassemble();
}
