#include "examples.h"

static void echo(XCode *c) {
    XLabel next = {0}, scan = {0}, done = {0};
    push(c,X_BX);
    mov64(c,X_BX,X_SI);
    x_bind(c,&next);
    x_imm(c,X_ADD,64,xr(X_BX),8);
    x_alu(c,X_MOV,64,X_SI,xm(X_BX,0),0);
    rr(c,X_XOR,X_AX,X_AX);
    x_alu(c,X_TEST,64,X_SI,xr(X_SI),0);
    x_branch(c,X_E,&done,1);
    x_imm(c,X_MOV,64,xr(X_DX),-1);
    x_bind(c,&scan);
    x_unary(c,X_INC,64,xr(X_DX));
    x_imm(c,X_CMP,8,xs(X_SI,X_DX,1,0),0);
    x_branch(c,X_NE,&scan,1);
    imm(c,X_DI,1);
    x_indirect(c,X_CALL,xsym("writer",0));
    rr(c,X_TEST,X_AX,X_AX);
    x_branch(c,X_NE,&done,1);
    x_lea(c,64,X_SI,xsym("newline",0));
    imm(c,X_DX,1);
    x_indirect(c,X_CALL,xsym("writer",0));
    rr(c,X_TEST,X_AX,X_AX);
    x_branch(c,X_E,&next,1);
    x_bind(c,&done);
    pop(c,X_BX);
    x_simple(c,X_RET);
    x_function(c,"blade_main");
}

static void echo_data(XCode *c) {
    x_reloc(c,X_ABS64,"rt_flush",0);
    x_define(c,"writer",X_DATA,false,8,0);
    x_put(c,'\n',1);
    x_define(c,"newline",X_RODATA,false,1,0);
}

static void numeric_main(XCode *c, const char *function) {
    push(c,X_AX); /* result slot and call alignment */
    imm(c,X_DI,28);
    x_call(c,function);
    x_alu(c,X_MOV,32,X_AX,xm(X_SP,0),1);
    imm(c,X_DI,1);
    mov64(c,X_SI,X_SP);
    imm(c,X_DX,4);
    x_call(c,"rt_flush");
    pop(c,X_CX);
    x_simple(c,X_RET);
    x_function(c,"blade_main");
}

static void fib(XCode *c) {
    XLabel recurse = {0};
    x_imm(c,X_CMP,32,xr(X_DI),2);
    x_branch(c,X_AE,&recurse,1);
    rr(c,X_MOV,X_AX,X_DI);
    x_simple(c,X_RET);
    x_bind(c,&recurse);
    push(c,X_BX);
    rr(c,X_MOV,X_BX,X_DI);
    x_unary(c,X_DEC,32,xr(X_DI));
    x_call(c,"fib");
    x_lea(c,32,X_DI,xm(X_BX,-2));
    rr(c,X_MOV,X_BX,X_AX);
    x_call(c,"fib");
    rr(c,X_ADD,X_AX,X_BX);
    pop(c,X_BX);
    x_simple(c,X_RET);
    x_function(c,"fib");
}

static void dot(XCode *c) {
    x_vec(c,XV_MOVDQU,256,0,0,xsym("a",0),0);
    x_vec(c,XV_VPMULLD,256,0,0,xsym("b",0),0);
    x_vec(c,XV_VEXTRACTI128,256,0,0,xr(1),1);
    x_simple(c,X_VZEROUPPER);
    x_vec(c,XV_PADDD,0,0,0,xr(1),0);
    for (int i = 0; i < 2; i++) {
        x_vec(c,XV_PSHUFD,0,1,0,xr(0),i ? 0xb1 : 0x4e);
        x_vec(c,XV_PADDD,0,0,0,xr(1),0);
    }
    x_movd(c,0,32,0,xr(X_AX),1);
    x_simple(c,X_RET);
    x_function(c,"dot");
    for (int i = 0; i < 8; ++i) x_put(c,17*i-50,4);
    x_define(c,"a",X_RODATA,true,4,0);
    for (int i = 0; i < 8; ++i) x_put(c,i*i-9,4);
    x_define(c,"b",X_RODATA,true,4,0);
}

int build(enum Example kind, uint8_t *image, XLayout *out) {
    static uint8_t arena[IMAGE_CAP];
    static XFix fix[32];
    static XReloc refs[1024];
    static XSymbol defs[64];
    XCode code = x_init(arena,sizeof arena,fix,32,refs,1024,defs,64);
    XCode *c = &code;
    XModule modules[3];
    modules[0] = x_linux(c);
    if (kind == ECHO) echo(c);
    else if (kind == FILE_SUM) file_main(c);
    else numeric_main(c,kind == FIB ? "fib" : "dot");
    modules[1] = x_module(c);
    if (kind == ECHO) echo_data(c);
    else if (kind == FILE_SUM) sha_module(c);
    else if (kind == FIB) fib(c);
    else dot(c);
    modules[2] = x_module(c);
    if (c->error) return -(int)c->error;
    return x_elf(modules,3,image,IMAGE_CAP,out);
}
