#include "scale.h"
#include "../../test/isa_x86_64/enc/elf64.h"
#include <sys/stat.h>

static uint8_t image[16u<<20];
static XLabel functions[FUNCTIONS];
static XFix calls[FUNCTIONS];

static XRM loc(const Kernel *f, unsigned v) {
    int r=f->location[v];
    return r>=0 ? xr(r) : xm(X_SP,(-r-1)*4);
}

static void kernel(XCode *c, const Kernel *f) {
    XLabel loop={0};
    if (f->frame) x_imm(c,X_SUB,64,xr(X_SP),f->frame);
    for (unsigned i=0; i<f->count; ++i) {
        unsigned a=f->a[i], b=f->b[i];
        switch (f->op[i]) {
        case M_CONST: case M_INIT:
            x_imm(c,X_MOV,32,loc(f,i),f->imm[i]);
            continue;
        case M_FIELD:
            x_alu(c,X_MOV,32,X_AX,xm(X_SI,4*f->imm[i]),0);
            break;
        case M_FOR:
            x_imm(c,X_MOV,32,loc(f,i),0);
            x_bind(c,&loop);
            continue;
        case M_AT:
            x_alu(c,X_MOV,32,X_AX,loc(f,a),0);
            x_alu(c,X_MOV,32,X_AX,xs(X_DI,X_AX,4,0),0);
            break;
        case M_PUT:
            x_alu(c,X_MOV,32,X_CX,loc(f,a),0);
            x_alu(c,X_MOV,32,X_AX,loc(f,b),0);
            x_alu(c,X_MOV,32,X_AX,xs(X_DI,X_CX,4,0),1);
            continue;
        case M_ADD: case M_MASK: case M_XOR: case M_MUL: case M_ACCUM:
            x_alu(c,X_MOV,32,X_AX,loc(f,a),0);
            if (f->op[i]==M_MUL) x_imul(c,32,X_AX,loc(f,b));
            else x_alu(c,f->op[i]==M_MASK ? X_AND : f->op[i]==M_XOR ? X_XOR : X_ADD,
                       32,X_AX,loc(f,b),0);
            if (f->op[i]==M_ACCUM) {
                x_alu(c,X_MOV,32,X_AX,loc(f,a),1);
                continue;
            }
            break;
        case M_END:
            x_imm(c,X_ADD,32,loc(f,a),1);
            x_imm(c,X_CMP,32,loc(f,a),f->trips);
            x_branch(c,X_B,&loop,0);
            continue;
        case M_RET:
            x_alu(c,X_MOV,32,X_AX,loc(f,a),0);
            if (f->frame) x_imm(c,X_ADD,64,xr(X_SP),f->frame);
            x_simple(c,X_RET);
            continue;
        default: c->error=X_BAD; return;
        }
        x_alu(c,X_MOV,32,X_AX,loc(f,i),1);
    }
}

/* Entry constructs two disjoint aligned borrows in its private frame.
   DI and SI are invariant across these leaf functions. */
static void driver(XCode *c, unsigned n) {
    enum { CONFIG=SAMPLES*4, OUTPUT=CONFIG+8 };
    x_imm(c,X_SUB,64,xr(X_SP),(OUTPUT+4*n+15)&~15u);
    for (unsigned i=0; i<SAMPLES; ++i) x_imm(c,X_MOV,32,xm(X_SP,i*4),sample(i));
    x_imm(c,X_MOV,32,xm(X_SP,CONFIG),GAIN);
    x_imm(c,X_MOV,32,xm(X_SP,CONFIG+4),OFFSET);
    x_lea(c,64,X_DI,xm(X_SP,0));
    x_lea(c,64,X_SI,xm(X_SP,CONFIG));
    for (unsigned i=0; i<n; ++i) {
        functions[i]=(XLabel){0};
        x_branch(c,X_CALL,&functions[i],0);
        x_alu(c,X_MOV,32,X_AX,xm(X_SP,OUTPUT+4*i),1);
    }
    x_imm(c,X_MOV,32,xr(X_AX),1);
    x_imm(c,X_MOV,32,xr(X_DI),1);
    x_lea(c,64,X_SI,xm(X_SP,OUTPUT));
    x_imm(c,X_MOV,32,xr(X_DX),4*n);
    x_simple(c,X_SYSCALL);
    x_imm(c,X_MOV,32,xr(X_DI),0);
    x_imm(c,X_CMP,32,xr(X_AX),4*n);
    x_set(c,X_NE,xr(X_DI));
    x_imm(c,X_MOV,32,xr(X_AX),60);
    x_simple(c,X_SYSCALL);
}

int emit(Module *m, const char *output) {
    XCode code=x_elf_begin(image,sizeof image,calls,FUNCTIONS);
    driver(&code,m->count);
    for (unsigned i=0; i<m->count; ++i) {
        x_bind(&code,&functions[i]);
        kernel(&code,&m->fn[i]);
    }
    if (!x_elf_finish(&code)) return 0;
    m->bytes=code.n;
    FILE *f=fopen(output,"wb");
    if (!f) return 0;
    size_t n=fwrite(image,1,code.n,f);
    return !fclose(f) && n==code.n && !chmod(output,0755);
}
