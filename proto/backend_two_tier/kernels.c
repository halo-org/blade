#include "kernels.h"
#include <string.h>

const char *const names[KERNELS] = {"quicksort","fib","dot","scan","mix"};

/* SSA value ids are returned at insertion; fill loop-carried inputs once
 * the backedge is built. The builder is not part of compile timing. */
#define INS(op,x,y,z,k) append(f,b,(Ins){op,{x,y,z},k})
#define ARG(n) INS(ARG,0,0,0,n)
#define LIT(n) INS(LIT,0,0,0,n)
#define BIN(op,x,y) INS(op,x,y,0,0)
#define PHI(x) BIN(PHI,x,0)
#define BACK(phi,x) (f->ins[phi].v[1] = (x))
#define JMP(dst) INS(JMP,0,0,0,dst)
#define BR(op,x,y,t,e) append(f,b,branch(op,x,y,t,e))
#define RET(x) INS(RET,x,0,0,0)

static void quicksort(Fn *f) {
    int b = 0;
    int a = ARG(0), lo = ARG(1), hi = ARG(2);
    int zero = LIT(0), one = LIT(1), two = LIT(2);
    int n = BIN(SUB,hi,lo);
    BR(BLT,n,two,7,1);
    b = 1;
    int end = BIN(SUB,hi,one), pivot = BIN(LOAD64,a,end);
    JMP(2);
    b = 2;
    int i = PHI(lo), j = PHI(lo);
    BR(BLT,j,end,3,6);
    b = 3;
    BIN(BOUNDS,j,end);
    int x = BIN(LOAD64,a,j);
    BR(BLT,x,pivot,4,5);
    b = 4;
    int tmp = BIN(LOAD64,a,i);
    INS(STORE64,a,j,tmp,0);
    INS(STORE64,a,i,x,0);
    int inc = BIN(ADD,i,one);
    JMP(5);
    b = 5;
    BACK(i,BIN(PHI,i,inc));
    INS(CAN_INC,j,0,0,0);
    BACK(j,BIN(ADD,j,one));
    JMP(2);
    b = 6;
    tmp = BIN(LOAD64,a,i);
    INS(STORE64,a,end,tmp,0);
    INS(STORE64,a,i,pivot,0);
    INS(CALL,a,lo,i,0);
    int right = BIN(ADD,i,one);
    INS(CALL,a,right,hi,0);
    JMP(7);
    b = 7;
    RET(zero);
}

static void fib(Fn *f) {
    int b = 0;
    int n = ARG(0), zero = LIT(0), one = LIT(1);
    INS(PUT,zero,0,0,0);
    INS(PUT,one,0,0,1);
    JMP(1);
    b = 1;
    int i = PHI(zero);
    BR(BLT,i,n,2,3);
    b = 2;
    int x = INS(GET,0,0,0,0), y = INS(GET,0,0,0,1);
    int sum = BIN(ADD,x,y);
    INS(PUT,y,0,0,0);
    INS(PUT,sum,0,0,1);
    INS(CAN_INC,i,0,0,0);
    BACK(i,BIN(ADD,i,one));
    JMP(1);
    b = 3;
    RET(INS(GET,0,0,0,0));
}

static void dot(Fn *f) {
    int b = 0;
    int x = ARG(0), y = ARG(1), n = ARG(2);
    int zero = LIT(0), one = LIT(1);
    JMP(1);
    b = 1;
    int i = PHI(zero), total = PHI(zero);
    BR(BLT,i,n,2,3);
    b = 2;
    BIN(BOUNDS,i,n);
    int a = BIN(LOAD64,x,i), c = BIN(LOAD64,y,i);
    int prod = BIN(MUL,a,c);
    BACK(total,BIN(ADD,total,prod));
    INS(CAN_INC,i,0,0,0);
    BACK(i,BIN(ADD,i,one));
    JMP(1);
    b = 3;
    RET(total);
}

static void scan(Fn *f) {
    int b = 0;
    int s = ARG(0), n = ARG(1), key = ARG(2);
    int zero = LIT(0), one = LIT(1);
    JMP(1);
    b = 1;
    int i = PHI(zero);
    BR(BLT,i,n,2,4);
    b = 2;
    BIN(BOUNDS,i,n);
    int ch = BIN(LOAD8,s,i);
    BR(BEQ,ch,key,4,3);
    b = 3;
    INS(CAN_INC,i,0,0,0);
    BACK(i,BIN(ADD,i,one));
    JMP(1);
    b = 4;
    RET(i);
}

static void mix(Module *m) {
    m->n = 2;
    Fn *f = &m->fn[1];
    int b = 0;
    int input = ARG(0);
    int r2 = INS(ROR32,input,0,0,2), r13 = INS(ROR32,input,0,0,13);
    int r22 = INS(ROR32,input,0,0,22);
    RET(BIN(XOR,BIN(XOR,r2,r13),r22));

    f = &m->fn[0];
    int data = ARG(0), n = ARG(1), salt = ARG(2);
    int zero = LIT(0), one = LIT(1);
    JMP(1);
    b = 1;
    int i = PHI(zero), h = PHI(zero);
    BR(BLT,i,n,2,3);
    b = 2;
    BIN(BOUNDS,i,n);
    int three = LIT(3), five = LIT(5), eight = BIN(ADD,three,five);
    int times = BIN(MUL,salt,eight), offset = LIT(17);
    int bias = BIN(ADD,times,offset);
    int sigma = INS(CALL,h,h,h,1);
    int x = BIN(LOAD32,data,i);
    int sum = BIN(ADD32,sigma,x);
    int low = BIN(ADD32,bias,zero);
    BACK(h,BIN(XOR,sum,low));
    INS(CAN_INC,i,0,0,0);
    BACK(i,BIN(ADD,i,one));
    JMP(1);
    b = 3;
    RET(h);
}

void kernel(Module *m, enum Kernel k) {
    memset(m,0,sizeof *m);
    m->n = 1;
    switch (k) {
    case QUICKSORT: quicksort(m->fn); break;
    case FIB: fib(m->fn); break;
    case DOT: dot(m->fn); break;
    case SCAN: scan(m->fn); break;
    case MIX: mix(m); break;
    default: break;
    }
}
