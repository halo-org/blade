#include "backend.h"
#include "elf64.h"

size_t standalone(const Image *image, const Word args[3], unsigned pointers,
                  const void *data, size_t size, void *buffer, size_t capacity) {
    if (size > 1048576 || capacity > UINT32_MAX || pointers > 7 || image->bytes > UINT32_MAX)
        return 0;
    XFix fix[12];
    XCode c=x_elf_begin(buffer,capacity,fix,12);
    XLabel body={0}, input={0};
    x_imm(&c,X_SUB,64,xr(X_SP),(size+15)&~(size_t)15);
    x_lea(&c,64,X_SI,xip(&input,0));
    x_alu(&c,X_MOV,64,X_DI,xr(X_SP),0);
    x_imm(&c,X_MOV,32,xr(X_CX),size);
    x_put(&c,0xa4f3,2); // rep movsb
    static const int regs[]={X_DI,X_SI,X_DX};
    for (int i=0;i<3;++i) {
        if ((pointers>>i)&1) {
            if (args[i]>size) return 0;
            x_lea(&c,64,regs[i],xm(X_SP,args[i]));
        } else x_imm(&c,X_MOV,64,xr(regs[i]),args[i]);
    }
    x_branch(&c,X_CALL,&body,0);
    x_stack(&c,0,64,xr(X_AX));
    x_alu(&c,X_MOV,64,X_SI,xr(X_SP),0);
    x_imm(&c,X_MOV,32,xr(X_DX),8+size);
    XLabel write={0}, error={0};
    x_bind(&c,&write);
    x_imm(&c,X_MOV,32,xr(X_DI),1);
    x_imm(&c,X_MOV,32,xr(X_AX),1);
    x_simple(&c,X_SYSCALL);
    x_imm(&c,X_CMP,64,xr(X_AX),-4);
    x_branch(&c,X_E,&write,1);
    x_imm(&c,X_CMP,64,xr(X_AX),0);
    x_branch(&c,X_LE,&error,1);
    x_alu(&c,X_ADD,64,X_SI,xr(X_AX),0);
    x_alu(&c,X_SUB,64,X_DX,xr(X_AX),0);
    x_branch(&c,X_NE,&write,1);
    x_alu(&c,X_XOR,32,X_DI,xr(X_DI),0);
    x_bind(&c,&error);
    x_imm(&c,X_MOV,32,xr(X_AX),60);
    x_simple(&c,X_SYSCALL);
    x_bind(&c,&body);
    x_bytes(&c,image->mem,image->bytes);
    x_bind(&c,&input);
    if (size) x_bytes(&c,data,size);
    return x_elf_finish(&c) ? c.n : 0;
}
