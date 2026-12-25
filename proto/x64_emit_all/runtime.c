#include "emit.h"

/* SysV argument registers; raw Linux results (negative errno on failure).
   The read and write leaves below preserve all argument registers. */
XModule x_linux(XCode *c) {
    static const struct { const char *name; uint16_t nr; } calls[] = {
        {"rt_read",0}, {"rt_write",1}, {"rt_close",3}, {"rt_fstat",5}, {"rt_mmap",9},
        {"rt_munmap",11}, {"rt_clock_gettime",228}, {"rt_exit_group",231},
        {"rt_openat",257}, {"rt_getrandom",318}
    };
    x_alu(c,X_XOR,32,X_BP,xr(X_BP),0);
    x_alu(c,X_MOV,64,X_DI,xm(X_SP,0),0);
    x_lea(c,64,X_SI,xm(X_SP,8));
    x_lea(c,64,X_DX,xs(X_SI,X_DI,8,8));
    x_imm(c,X_AND,64,xr(X_SP),-16);
    x_call(c,"blade_main");
    x_alu(c,X_MOV,32,X_DI,xr(X_AX),0);
    x_call(c,"rt_exit_group");
    x_function(c,"_start");
    for (unsigned i = 0; i < sizeof calls / sizeof *calls; ++i) {
        if (calls[i].nr == 9 || calls[i].nr == 257)
            x_alu(c,X_MOV,64,X_R10,xr(X_CX),0);
        x_imm(c,X_MOV,32,xr(X_AX),calls[i].nr);
        x_simple(c,X_SYSCALL);
        x_simple(c,calls[i].nr == 231 ? X_UD2 : X_RET);
        x_function(c,calls[i].name);
    }

    /* rt_fill(fd, buffer, capacity): refill on demand, returning count/EOF. */
    XLabel again = {0};
    x_stack(c,0,64,xr(X_CX));
    x_bind(c,&again);
    x_call(c,"rt_read");
    x_imm(c,X_CMP,64,xr(X_AX),-4);
    x_branch(c,X_E,&again,1);
    x_stack(c,1,64,xr(X_CX));
    x_simple(c,X_RET);
    x_function(c,"rt_fill");

    /* rt_flush(fd, buffer, length): drain partial writes; 0 or -errno. */
    XLabel more = {0}, success = {0}, done = {0}, sent = {0};
    x_stack(c,0,64,xr(X_CX));
    x_bind(c,&more);
    x_alu(c,X_TEST,64,X_DX,xr(X_DX),0);
    x_branch(c,X_E,&success,1);
    x_call(c,"rt_write");
    x_imm(c,X_CMP,64,xr(X_AX),-4);
    x_branch(c,X_E,&more,1);
    x_alu(c,X_TEST,64,X_AX,xr(X_AX),0);
    x_branch(c,X_G,&sent,1);
    x_branch(c,X_S,&done,1);
    x_imm(c,X_MOV,64,xr(X_AX),-5); /* no progress: EIO */
    x_branch(c,X_JMP,&done,1);
    x_bind(c,&sent);
    x_alu(c,X_ADD,64,X_SI,xr(X_AX),0);
    x_alu(c,X_SUB,64,X_DX,xr(X_AX),0);
    x_branch(c,X_JMP,&more,1);
    x_bind(c,&success);
    x_alu(c,X_XOR,32,X_AX,xr(X_AX),0);
    x_bind(c,&done);
    x_stack(c,1,64,xr(X_CX));
    x_simple(c,X_RET);
    x_function(c,"rt_flush");
    return x_module(c);
}
