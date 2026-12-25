/* Host-side emitter. Every target instruction, including input preparation,
   timing and checksum, is encoded directly with Blade's T51 encoder. */
#include "elf64.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sys/stat.h>

#ifndef SEED_DELTA
#define SEED_DELTA 0
#endif
static uint8_t image[4096];
static XCode code;
static XLabel labels[512], *fail;
static int nlabels;
static XFix fix[1024];
static XLabel *label(void) {
    if (nlabels == 512) abort();
    return &labels[nlabels++];
}
static void bind(XLabel *l) { x_bind(&code,l); }
static void jump(int cc, XLabel *l) { x_branch(&code,cc,l,0); }
static void near(int cc, XLabel *l) { x_branch(&code,cc,l,1); }
static void align_code(int n) { while (!code.error && code.n % n) x_simple(&code,X_NOP); }
static void data(XLabel *l, const void *p, int n) { bind(l); x_bytes(&code,p,n); }

/* The low-address mapping lets array references use one scaled index and
   a disp32. All live spans are disjoint slices of this private allocation. */
enum { BASE=0x10000000, TS=BASE, RECORD=BASE+16, LEFT=BASE+32,
       TMP=BASE+64, BUF=BASE+4096 };
enum { A=X_AX, C=X_CX, D=X_DX, B=X_BX, P=X_BP, I=X_SI, J=X_DI,
       R8=X_R8, R9=X_R9, R10=X_R10, R11=X_R11, R12=X_R12,
       R13=X_R13, R14=X_R14, R15=X_R15 };
static XRM mem(int addr) { return xm(X_NONE,addr); }
static XRM at(int addr, int index, int scale) { return xs(X_NONE,index,scale,addr); }
static void op(int kind, int reg, XRM src) { x_alu(&code,kind,32,reg,src,0); }
static void imm(int kind, int reg, int val) { x_imm(&code,kind,32,xr(reg),val); }
static void mov(int r, int v) { imm(X_MOV,r,v); }
static void copy(int d, int s) { op(X_MOV,d,xr(s)); }
static void load(int d, XRM m) { op(X_MOV,d,m); }
static void save(XRM m, int s) { x_alu(&code,X_MOV,32,s,m,1); }
static void write32(XRM m, int v) { x_imm(&code,X_MOV,32,m,v); }
static void lea(int r, XRM m) { x_lea(&code,32,r,m); }
static void byte(int r, XRM m) { x_extend(&code,0,32,r,8,m); }
static void cmp(int a, int b) { op(X_CMP,a,xr(b)); }
static void test(int r) { op(X_TEST,r,xr(r)); }
static void inc(int r) { x_unary(&code,X_INC,32,xr(r)); }
static void dec(int r) { x_unary(&code,X_DEC,32,xr(r)); }
static void store(int w, XRM m, int r) { x_alu(&code,X_MOV,w,r,m,1); }
static void shl(int r, int n) { x_shift(&code,X_SHL,32,xr(r),n); }
static void shr(int r, int n) { x_shift(&code,X_SHR,32,xr(r),n); }
static void check_imm(int w, XRM m, int v) {
    x_imm(&code,X_CMP,w,m,v); jump(X_NE,fail);
}
static void push(int r) { x_stack(&code,0,64,xr(r)); }
static void pop(int r) { x_stack(&code,1,64,xr(r)); }
static void ret(void) { x_simple(&code,X_RET); }
static void syscall_ins(void) { x_simple(&code,X_SYSCALL); }
static void literal64(int r, uint64_t v) { x_imm(&code,X_MOV,64,xr(r),(int64_t)v); }

/* SplitMix64: B is state, A result, D scratch. */
static void seed(int initial) {
    mov(B,initial+SEED_DELTA);
    literal64(R10,UINT64_C(0x9e3779b97f4a7c15));
    literal64(R11,UINT64_C(0xbf58476d1ce4e5b9));
    literal64(R12,UINT64_C(0x94d049bb133111eb));
}
static void random_word(void) {
    x_alu(&code,X_ADD,64,B,xr(R10),0);
    x_alu(&code,X_MOV,64,A,xr(B),0);
    const int shift[] = {30,27,31};
    for (int i=0;i<3;i++) {
        x_alu(&code,X_MOV,64,D,xr(A),0);
        x_shift(&code,X_SHR,64,xr(D),shift[i]);
        x_alu(&code,X_XOR,64,A,xr(D),0);
        if (i != 2) x_imul(&code,64,A,xr(i ? R12 : R11));
    }
}
static void fold(int r) {
    x_alu(&code,X_XOR,64,B,xr(r),0);
    x_imul(&code,64,B,xr(R10));
}

#include "mini.h"
#include "sat.h"

typedef struct {
    const char *path;
    int bytes, dump;
    void (*prepare)(void), (*run)(void), (*checksum)(void), (*constants)(void);
} Work;

static void now(void) {
    mov(A,228); mov(J,1); mov(I,TS); syscall_ins(); /* clock_gettime(MONOTONIC) */
    test(A); jump(X_NE,fail);
    x_imuli(&code,64,A,mem(TS),1000000000);
    x_alu(&code,X_ADD,64,A,mem(TS+8),0);
}

static void generate(Work work) {
    code = x_elf_begin(image,sizeof(image),fix,1024);
    nlabels = 0;
    for (int i=0;i<512;i++) labels[i] = (XLabel){0};
    fail = label();
    XLabel *sample = label(), *start = label(), *run = label();
    XLabel *sum = label(), *exit_ = label();
    mov(A,9); mov(J,BASE); mov(I,4096+work.bytes); mov(D,3);
    mov(R10,0x22); mov(R8,-1); mov(R9,0); syscall_ins(); /* private anonymous RW */
    x_imm(&code,X_CMP,64,xr(A),BASE); jump(X_NE,fail);
#ifdef DUMP
    write32(mem(LEFT),1);
#else
    write32(mem(LEFT),6); /* one warmup, five measured runs like ref_c */
#endif
    bind(sample);
    jump(X_CALL,start);
    now(); x_alu(&code,X_MOV,64,A,mem(RECORD),1);
    jump(X_CALL,run);
    now(); x_alu(&code,X_SUB,64,A,mem(RECORD),0);
    x_alu(&code,X_MOV,64,A,mem(RECORD),1);
    literal64(R10,1099511628211ULL);
    jump(X_CALL,sum);
    x_alu(&code,X_MOV,64,B,mem(RECORD+8),1);
#ifdef DUMP
    mov(I,BUF); mov(D,work.dump);
#else
    mov(I,RECORD); mov(D,16);
#endif
    XLabel *write_more = label();
    mov(J,1); bind(write_more);
    mov(A,1); syscall_ins(); test(A); jump(X_LE,fail);
    op(X_ADD,I,xr(A)); op(X_SUB,D,xr(A)); near(X_NE,write_more);
    x_unary(&code,X_DEC,32,mem(LEFT)); jump(X_NE,sample);
    mov(J,0); jump(X_JMP,exit_);
    bind(fail); mov(J,1);
    bind(exit_); mov(A,60); syscall_ins();
    bind(start); work.prepare(); ret();
    align_code(32); bind(run); work.run(); ret();
    bind(sum); work.checksum(); ret();
    if (work.constants) work.constants();
    if (!x_elf_finish(&code)) {
        fprintf(stderr,"%s: encoder error %d, offset %u\n",work.path,code.error,code.n);
        exit(1);
    }
    FILE *f = fopen(work.path,"wb");
    if (!f || fwrite(image,1,code.n,f) != code.n || fclose(f) || chmod(work.path,0755)) {
        perror(work.path); exit(1);
    }
}

int main(void) {
    generate((Work){"mini_compile.elf",MC_BYTES,MC_BYTES,
                    mc_input,mc_run,mc_sum,mc_data});
    generate((Work){"sat_tiny.elf",SAT_BYTES,SAT_DUMP,
                    sat_input,sat_run,sat_sum,NULL});
    return 0;
}
