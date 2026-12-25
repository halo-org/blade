#include "kernels.h"
#include <string.h>

const char *const names[KERNELS] = {"quicksort","fib","dot","byte_scan","hash_mix","btree_search","tail_sum","picker","stride"};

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
    BR(BLT,n,two,8,1);
    b = 1;
    int end = BIN(SUB,hi,one), pivot = BIN(LOAD64,a,end);
    JMP(2);
    b = 2;
    int i = PHI(lo), j = PHI(lo);
    BR(BLT,j,end,3,7);
    b = 3;
    BIN(BOUNDS,j,end);
    int x = BIN(LOAD64,a,j);
    BR(BLT,x,pivot,4,5);
    // Swap with self on the false arm. The join selects an index, not
    // a speculative load, so the selector may coalesce this into CMOV.
    b = 4; JMP(6);
    b = 5; JMP(6);
    b = 6;
    int pos = BIN(PHI,i,j), tmp = BIN(LOAD64,a,pos);
    INS(STORE64,a,j,tmp,0);
    INS(STORE64,a,pos,x,0);
    int take = BIN(ULT,x,pivot);
    BACK(i,BIN(ADD,i,take));
    INS(CAN_INC,j,0,0,0);
    BACK(j,BIN(ADD,j,one));
    JMP(2);
    b = 7;
    tmp = BIN(LOAD64,a,i);
    INS(STORE64,a,end,tmp,0);
    INS(STORE64,a,i,pivot,0);
    INS(CALL,a,lo,i,0);
    int right = BIN(ADD,i,one);
    INS(CALL,a,right,hi,0);
    JMP(8);
    b = 8;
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
    int a = BIN(LOAD32,x,i), c = BIN(LOAD32,y,i);
    int prod = BIN(MUL,a,c);
    BACK(total,BIN(ADD,total,prod));
    INS(CAN_INC,i,0,0,0);
    BACK(i,BIN(ADD,i,one));
    JMP(1);
    b = 3;
    RET(total);
}

static void scan(Fn *f, Op load) {
    int b = 0;
    int s = ARG(0), n = ARG(1), key = ARG(2);
    int zero = LIT(0), one = LIT(1);
    JMP(1);
    b = 1;
    int i = PHI(zero);
    BR(BLT,i,n,2,4);
    b = 2;
    BIN(BOUNDS,i,n);
    int ch = BIN(load,s,i);
    if (load == LOAD8) BR(BEQ,ch,key,4,3);
    else BR(BLT,key,ch,4,3);
    b = 3;
    INS(CAN_INC,i,0,0,0);
    BACK(i,BIN(ADD,i,one));
    JMP(1);
    b = 4;
    RET(i);
}

static int rotate32(Fn *f, int x, int bits) {
    int b = 0;
    int lo = INS(SHR32,x,0,0,bits), hi = INS(SHL32,x,0,0,32-bits);
    return BIN(OR,lo,hi);
}

static void mix(Module *m) {
    m->n = 3;
    Fn *f = &m->fn[2];
    int b = 0;
    int x0 = ARG(0);
    RET(rotate32(f,x0,2));
    f = &m->fn[1];
    int input = ARG(0);
    int r2 = INS(CALL,input,input,input,2), r13 = rotate32(f,input,13);
    int r22 = rotate32(f,input,22);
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
    int bias = BIN(ADD,times,BIN(ADD,offset,INS(UDIV,salt,0,0,7)));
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

// Packed B-tree: 16 ordered separators per node, 17 children. Return
// the external leaf index reached by descending through upper bounds.
static void btree(Module *m) {
    m->n = 2;
    scan(m->fn+1,LOAD32);
    Fn *f = m->fn;
    int b = 0;
    int a = ARG(0), nodes = ARG(1), key = ARG(2);
    int zero = LIT(0), one = LIT(1), width = LIT(16), factor = LIT(17);
    JMP(1);
    b = 1;
    int node = PHI(zero);
    BR(BLT,node,nodes,2,3);
    b = 2;
    BIN(BOUNDS,node,nodes);
    INS(CAN_INC,node,0,0,0);
    int ptr = BIN(ADD,a,INS(SHL,node,0,0,6));
    int slot = INS(CALL,ptr,width,key,1);
    int child = BIN(ADD,BIN(MUL,node,factor),one);
    BACK(node,BIN(ADD,child,slot));
    JMP(1);
    b = 3;
    RET(node);
}

static void tail_sum(Fn *f) {
    int b = 0;
    int n = ARG(0), x = ARG(1), y = ARG(2);
    int zero = LIT(0), one = LIT(1);
    BR(BEQ,n,zero,1,2);
    b = 1;
    RET(x);
    b = 2;
    int next = BIN(SUB,n,one);
    int sum = BIN(ADD,BIN(XOR,x,n),y);
    RET(INS(CALL,next,y,sum,0));
}

static void picker(Fn *f) {
    int b = 0;
    int x = ARG(0), y = ARG(1), z = ARG(2);
    int a = BIN(MUL,x,LIT(3)), c = BIN(MUL,y,LIT(5));
    int times = INS(SHL,x,0,0,2), address = BIN(ADD,times,z);
    BR(BLT,x,y,1,2);
    b = 1; JMP(3);
    b = 2; JMP(3);
    b = 3;
    int choice = BIN(PHI,a,c);
    int nine = BIN(MUL,address,LIT(9));
    RET(BIN(ADD,choice,nine));
}

static void stride(Fn *f) {
    int b = 0;
    int n = ARG(0), offset = ARG(1), bound = ARG(2);
    int zero = LIT(0), three = LIT(3), two = LIT(2), factor = LIT(17);
    JMP(1);
    b = 1;
    int i = PHI(three), total = PHI(zero);
    BIN(BOUNDS,offset,bound);
    BR(BLT,i,n,2,3);
    b = 2;
    int product = BIN(MUL,i,factor);
    int x = BIN(ADD,product,offset);
    BACK(total,BIN(XOR,total,x));
    BACK(i,BIN(ADD,i,two));
    JMP(1);
    b = 3;
    RET(total);
}

void kernel(Module *m, enum Kernel k) {
    memset(m,0,sizeof *m);
    m->n = 1;
    switch (k) {
    case QUICKSORT: quicksort(m->fn); break;
    case FIB: fib(m->fn); break;
    case DOT: dot(m->fn); break;
    case SCAN: scan(m->fn,LOAD8); break;
    case MIX: mix(m); break;
    case BTREE: btree(m); break;
    case TAIL_SUM: tail_sum(m->fn); break;
    case PICKER: picker(m->fn); break;
    case STRIDE: stride(m->fn); break;
    default: break;
    }
}

#define ADDI(b,op,x,y,z,k) append(f,b,(Ins){op,{x,y,z},k})
void pressure_case(Module *m) {
    memset(m,0,sizeof *m);
    m->n = 2;
    Fn *f = m->fn;
    int x = ADDI(0,ARG,0,0,0,0), y = ADDI(0,ARG,0,0,0,1);
    int v[40];
    for (int j = 0; j < 40; ++j) {
        int k = ADDI(0,LIT,0,0,0,j+1);
        v[j] = ADDI(0,ADD,x,k,0,0);
    }
    int first = ADDI(0,ADD,x,y,0,0), second = ADDI(0,ADD,y,x,0,0);
    int r = ADDI(0,CALL,y,x,y,1);
    r = ADDI(0,ADD,r,first,0,0);
    r = ADDI(0,ADD,r,second,0,0);
    for (int j = 0; j < 40; ++j) r = ADDI(0,XOR,r,v[j],0,0);
    ADDI(0,RET,r,0,0,0);
    f = m->fn+1;
    x = ADDI(0,ARG,0,0,0,0); y = ADDI(0,ARG,0,0,0,1);
    ADDI(0,CAN_INC,x,0,0,0);
    int result = ADDI(0,SUB,x,y,0,0);
    ADDI(0,RET,result,0,0,0);
}
