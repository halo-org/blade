#include "compiler.h"

static void random_word(Code *g) {
    XCode *c = &g->x;
    lit(c,AX,UINT64_C(0x9e3779b97f4a7c15));
    op(c,X_ADD,BP,AX);
    mov(c,AX,BP);
    mix(g);
}

static void floats(XCode *c, unsigned offset) {
    x_extend(c,0,32,DX,8,xr(AX));
    x_imm(c,X_SUB,32,xr(DX),128);
    x_form(c,0x92a,128,0,32,xr(DX),-1,0,0); /* cvtsi2ss */
    x_vec(c,XV_MULSS,0,0,0,xr(3),0);
    x_form(c,0x911,128,0,32,xs(R15,BX,4,offset),-1,0,0);
}

static void prepare(Code *g, Loop ir) {
    static const char corpus[] = "fn verify(v: *Node) -> bool {\n"
        "\tif (v.len == 0) { return false; } // empty\n"
        "\tlog(\"range: \", [v.start, v.end]);\n"
        "\treturn v.end <= max;\n}\n";
    XCode *c = &g->x;
    XLabel *again = label(g), *data = label(g), *start = label(g);
    lit(c,BX,0);
    if (ir.op == SHA) {
        jump(c,X_JMP,start);
        bind(c,data);
        for (int i = 0; i < 32; ++i) x_put(c,i < 16 ? i : 16,1);
        bind(c,start);
        x_vec(c,XV_MOVDQU,0,0,0,xip(data,0),0);
        x_vec(c,XV_MOVDQU,0,1,0,xip(data,16),0);
        bind(c,again);
        x_vec(c,XV_MOVDQA_ST,0,0,0,xs(R15,BX,1,0),0);
        x_vec(c,XV_PADDB,0,0,0,xr(1),0);
        imm(c,X_ADD,BX,16);
    } else if (ir.op == SCAN) {
        jump(c,X_JMP,start);
        bind(c,data);
        x_bytes(c,corpus,sizeof corpus-1);
        bind(c,start);
        x_lea(c,64,R13,xip(data,0));
        lit(c,BP,2);
        bind(c,again);
        random_word(g);
        lit(c,DX,0);
        lit(c,CX,sizeof corpus-1);
        x_unary(c,X_DIV,64,xr(CX));
        x_lea(c,64,SI,xs(R13,DX,1,0));
        op(c,X_SUB,CX,DX);
        lit(c,AX,ir.n);
        op(c,X_SUB,AX,BX);
        op(c,X_CMP,CX,AX);
        x_cmov(c,X_A,64,CX,xr(AX));
        x_lea(c,64,DI,xs(R15,BX,1,0));
        op(c,X_ADD,BX,CX);
        x_put(c,0xa4f3,2); /* rep movsb */
    } else {
        lit(c,BP,ir.op == QUICK ? 1 : 3);
        if (ir.op == DOT) {
            lit(c,AX,0x3c800000); /* 1/64 */
            x_form(c,0x56e,128,3,32,xr(AX),-1,0,0);
        }
        bind(c,again);
        random_word(g);
        if (ir.op == QUICK) store(c,xs(R15,BX,8,0),AX);
        else {
            floats(c,0);
            x_shift(c,X_SHR,64,xr(AX),32);
            floats(c,ir.y.offset);
        }
        imm(c,X_ADD,BX,1);
    }
    imm(c,X_CMP,BX,ir.n);
    jump(c,X_B,again);
}

static void clock_read(XCode *c, int offset, XLabel *fail) {
    lit(c,AX,228); /* clock_gettime(CLOCK_MONOTONIC, ...) */
    lit(c,DI,1);
    x_lea(c,64,SI,xm(SP,offset));
    x_simple(c,X_SYSCALL);
    op(c,X_TEST,AX,AX);
    jump(c,X_NE,fail);
}

static void checked_sum(Code *g, Loop ir, XLabel *fail) {
    XCode *c = &g->x;
    if (ir.op == QUICK && ir.n > 1) {
        XLabel *again = label(g);
        lit(c,AX,1);
        bind(c,again);
        load(c,CX,xs(R15,AX,8,-8));
        x_alu(c,X_CMP,64,CX,xs(R15,AX,8,0),0);
        jump(c,X_A,fail);
        imm(c,X_ADD,AX,1);
        imm(c,X_CMP,AX,ir.n);
        jump(c,X_B,again);
    }
    if (ir.op == SCAN || ir.op == QUICK) {
        x_lea(c,64,AX,xm(R15,ir.op == SCAN ? ir.y.offset : 0));
        lit(c,CX,ir.n);
        checksum(g,ir.op == SCAN);
        mov(c,R12,AX);
    }
    store(c,xm(SP,32),R12);
}

/* One unsampled run, then five samples as in bench/ref_c/main.c. Each
   record holds two timespecs, a checksum and (SHA only) all digest lanes. */
bool release(Loop ir, bool avx2, Code *g, uint8_t *buf) {
    Plan p;
    if (!schedule(ir,avx2,&p)) return false;
    g->stats = (Stats){.bounds=p.guards};
    g->next = 0;
    g->x = x_elf_begin(buf,MAX_CODE,g->fix,256);
    XCode *c = &g->x;
    XLabel *sample = label(g), *fail = label(g), *exit = label(g);
    lit(c,AX,9); /* mmap(NULL, bytes, RW, PRIVATE | ANONYMOUS, -1, 0) */
    lit(c,DI,0);
    lit(c,SI,ir.memory);
    lit(c,DX,3);
    lit(c,R10,34);
    lit(c,R8,UINT64_MAX);
    lit(c,R9,0);
    x_simple(c,X_SYSCALL);
    op(c,X_TEST,AX,AX);
    jump(c,X_S,fail);
    mov(c,R15,AX);
    if (ir.memory >= (4u << 20)) {
        /* Optional THP hint for long streaming allocations; correctness
           and alignment only require the original mmap contract. */
        lit(c,AX,28);
        mov(c,DI,R15);
        lit(c,DX,14);
        x_simple(c,X_SYSCALL);
    }
    imm(c,X_SUB,SP,208);
    lit(c,R14,6);
    bind(c,sample);
    prepare(g,ir);
    clock_read(c,0,fail);
    switch (ir.op) {
    case QUICK: quicksort(g,&p); break;
    case DOT: case SCAN: vector_loop(g,&p); break;
    case SHA: sha256(g,&p); break;
    default: return false;
    }
    clock_read(c,16,fail);
    checked_sum(g,ir,fail);
    lit(c,AX,1);
    lit(c,DI,1);
    mov(c,SI,SP);
    int size = ir.op == SHA ? 72 : 40;
    lit(c,DX,size);
    x_simple(c,X_SYSCALL);
    imm(c,X_CMP,AX,size);
    jump(c,X_NE,fail);
    x_unary(c,X_DEC,64,xr(R14));
    jump(c,X_NE,sample);
    lit(c,DI,0);
    jump(c,X_JMP,exit);
    bind(c,fail);
    lit(c,DI,1);
    bind(c,exit);
    lit(c,AX,60);
    x_simple(c,X_SYSCALL);
    return x_elf_finish(c);
}
