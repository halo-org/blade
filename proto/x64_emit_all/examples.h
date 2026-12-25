#ifndef BLADE_EXAMPLES_H
#define BLADE_EXAMPLES_H
#include "emit.h"

enum Example { ECHO, FILE_SUM, FIB, DOT, N_EXAMPLES };
enum { IMAGE_CAP = 65536 };
int build(enum Example kind, uint8_t *image, XLayout *out);
void file_main(XCode *c);
void sha_module(XCode *c);

/* Short forms for common operands used in the programs. */
static inline void rr(XCode *c, enum XAlu op, int dst, int src) {
    x_alu(c,op,32,dst,xr(src),0);
}
static inline void mov64(XCode *c, int dst, int src) {
    x_alu(c,X_MOV,64,dst,xr(src),0);
}
static inline void imm(XCode *c, int dst, int value) {
    x_imm(c,X_MOV,32,xr(dst),value);
}
static inline void push(XCode *c, int r) { x_stack(c,0,64,xr(r)); }
static inline void pop(XCode *c, int r) { x_stack(c,1,64,xr(r)); }
#endif
