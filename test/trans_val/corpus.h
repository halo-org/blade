typedef uint64_t U;
typedef unsigned char Byte;
typedef U Kernel(U,U,U,Byte *);
#define COUNT(a) (sizeof(a)/sizeof((a)[0]))
#define ALL(X) X(record) X(record_at) X(copy8) X(exchange) X(scan) X(partition) X(search) \
    X(step_sum) X(step_xor) X(nested) X(matrix) X(twoloops) X(fold) X(fold2) X(scaled) \
    X(spill) X(slots) X(callee) X(outer) X(twice) X(calls) X(held) X(round256) X(lexer)
#define DECL(name) extern Kernel name; \
    extern const uint8_t __start_fn_##name[], __stop_fn_##name[];
ALL(DECL)
#define MIR(name, ...) static const TvOp mir_##name[] = { __VA_ARGS__ }
#define K(d,n) {TV_IMM,d,0,0,0,0,n}
#define B(op,d,a,b) {TV_##op,d,a,b,0,0,0}
#define I(op,d,a,k) {TV_##op,d,a,0,0,0,k}
#define BR(op,a,b,t) {TV_##op,0,a,b,0,0,t}
#define R(a) B(RET,0,a,0)
#define LOOP(mask) {TV_LOOP,0,0,0,0,0,mask}
#define LINK(a,b,m,d) {TV_LINK,0,a,b,(uint8_t)(m),0,d}
#define DEC(a) K(21,1), B(SUB,a,a,21)
#define AGAIN(a,t) K(21,0), BR(BNE,a,21,t)
#define CALL(d,a,b) {TV_CALL,d,a,b,2,3,(uintptr_t)__start_fn_callee}
#define ADDI(d,a,n) K(21,n), B(ADD,d,a,21)
#define MULI(d,a,n) K(21,n), B(MUL,d,a,21)

MIR(record, ADDI(4,3,8), B(LOAD,5,4,0), B(ADD,5,5,0), ADDI(6,3,16),
    B(STORE8,0,6,1), B(STORE,0,4,5), R(5));
MIR(record_at, MULI(4,0,24), B(ADD,4,4,3), B(LOAD,5,4,0), B(XOR,5,5,1),
    ADDI(4,4,8), B(STORE,0,4,5), R(5));
MIR(copy8, LOOP(4), LINK(1,0,1,-1), LINK(1,0,0,-1), LINK(3,1,-1,0),
    DEC(0), B(ADD,4,1,0), B(LOAD8,5,4,0), B(ADD,4,3,0), B(STORE8,0,4,5), AGAIN(0,0), R(2));
MIR(exchange, B(ADD,4,3,0), B(ADD,5,3,1), B(LOAD8,6,4,0), B(LOAD8,7,5,0),
    B(STORE8,0,4,7), B(STORE8,0,5,6), R(6));
MIR(scan, LOOP(15), DEC(0), B(ADD,4,3,0), B(LOAD8,5,4,0), BR(BEQ,5,1,9),
    AGAIN(0,0), R(2), R(0));
MIR(partition, LOOP(14), LINK(3,0,1,-1), DEC(0), B(ADD,4,3,0), B(LOAD8,5,4,0),
    BR(BLT,5,1,13), DEC(2), B(ADD,6,3,2), B(LOAD8,7,6,0), B(STORE8,0,4,7),
    B(STORE8,0,6,5), AGAIN(0,0), R(2));
MIR(search, LOOP(15), B(ADD,4,0,1), I(SHR,4,4,1), B(ADD,5,3,4), B(LOAD8,6,5,0),
    BR(BLT,6,2,9), ADDI(1,4,0), BR(JMP,0,0,11), ADDI(0,4,1), BR(BLT,0,1,0), R(0));
#define STEP(op) K(4,0), LOOP(2), LINK(3,4,1,0), LINK(3,0,1,0), B(ADD,5,3,4), \
    B(LOAD8,6,5,0), B(op,1,1,6), ADDI(4,4,1), BR(BNE,4,0,1), R(1)
MIR(step_sum, STEP(ADD));
MIR(step_xor, STEP(XOR));
MIR(nested, LOOP(7), ADDI(4,2,1), LOOP(23), MULI(1,1,9), B(ADD,1,1,0),
    DEC(4), AGAIN(4,3), DEC(0), AGAIN(0,0), R(1));
MIR(matrix, LOOP(15), ADDI(4,2,1), LOOP(31), DEC(4), B(ADD,5,3,4), B(LOAD8,6,5,0),
    B(XOR,1,1,6), MULI(1,1,5), AGAIN(4,3), DEC(0), AGAIN(0,0), R(1));
MIR(twoloops, LOOP(7), MULI(1,1,5), B(XOR,1,1,2), DEC(0), AGAIN(0,0),
    LOOP(6), MULI(1,1,9), B(XOR,1,1,2), DEC(2), AGAIN(2,8), R(1));
MIR(fold, K(4,0), MULI(5,0,3), B(ADD,1,1,5), ADDI(4,4,1), K(6,8), BR(BNE,4,6,1), R(1));
MIR(fold2, K(4,0), MULI(5,4,11), B(ADD,1,1,5), ADDI(4,4,1), K(6,8), BR(BNE,4,6,1), R(1));
MIR(scaled, LOOP(7), LINK(0,0,23,0), MULI(4,0,24), B(ADD,4,4,2),
    B(ADD,1,1,4), B(XOR,1,1,0), DEC(0), AGAIN(0,0), R(1));
MIR(spill, LOOP(11), DEC(0), B(ADD,4,3,0), B(LOAD8,5,4,0), B(XOR,1,1,5), AGAIN(0,0), R(1));
MIR(slots, LOOP(7), B(ADD,1,1,0), B(XOR,2,2,0), DEC(0), AGAIN(0,0), B(ADD,4,1,2), R(4));
MIR(callee, ADDI(4,3,1), B(STORE8,0,4,1), B(SUB,5,2,0), R(5));
MIR(outer, CALL(4,0,1), B(ADD,4,4,1), R(4));
MIR(twice, CALL(4,0,1), CALL(5,1,0), B(ADD,4,4,5), R(4));
MIR(calls, LOOP(15), CALL(1,0,1), DEC(0), AGAIN(0,0), R(1));
MIR(held, B(XOR,4,1,2), CALL(5,0,1), B(ADD,4,4,5), R(4));

#define GET(d,i) ADDI(23,3,4*i), B(LOAD32,d,23,0)
#define PUT(i,v) ADDI(23,3,4*i), B(STORE32,0,23,v)
#define SIGMA(d,x,r,s,t) I(ROR32,d,x,r), I(ROR32,22,x,s), B(XOR32,d,d,22), \
    I(ROR32,22,x,t), B(XOR32,d,d,22)
MIR(round256, GET(4,0), GET(5,1), GET(6,2), GET(7,3), GET(8,4), GET(9,5), GET(10,6), GET(11,7),
    SIGMA(12,8,6,11,25), B(AND32,13,8,9), B(NOT32,14,8,0), B(AND32,14,14,10),
    B(XOR32,13,13,14), B(ADD32,12,12,13), B(ADD32,12,12,11), B(ADD32,12,12,0), B(ADD32,12,12,1),
    SIGMA(13,4,2,13,22), B(XOR32,14,5,6), B(AND32,14,14,4), B(AND32,15,5,6), B(XOR32,14,14,15),
    B(ADD32,13,13,14), B(ADD32,13,13,12), B(ADD32,12,12,7),
    PUT(7,10), PUT(6,9), PUT(5,8), PUT(4,12), PUT(3,6), PUT(2,5), PUT(1,4), PUT(0,13), R(2));

MIR(lexer, LOOP(11), DEC(0), B(ADD,4,3,0), B(LOAD8,5,4,0), K(6,48), B(SUB,5,5,6),
    K(6,9), BR(BLT,6,5,14), MULI(1,1,10), B(ADD,1,1,5), AGAIN(0,0), R(1));
