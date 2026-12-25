/* Each case is a VC over [xlo,xhi] and [ylo,yhi]. Operands are zero-based
 * references to earlier words. No proof hints are supplied to solve(). */
#include "blade.h"
#define W UINT64_MAX
#define D UINT64_C(4294967295)
#define U64 {0,W}
#define U32 {0,D}
#define R(lo,hi) {lo,hi}
#define NIL {0,0}
#define X0 {X,0,0,0}
#define Y1 {Y,0,0,0}
#define K(k) {LITERAL,0,0,k}
#define I(op,a,k) {op,a,0,k}
#define B(op,a,b) {op,a,b,0}
#define VC_CASE(name,w,x,y,...) \
    {name,{w,sizeof((Expr[]){__VA_ARGS__})/sizeof(Expr),{x,y},{__VA_ARGS__}}}

typedef struct { const char *name; BV vc; } Case;
static const Case good[] = {
    VC_CASE("pointer tag range",64,U64,NIL,
        X0,K(7),B(AND,0,1),K(8),B(ULT,2,3)),
    VC_CASE("ModRM reg extraction",32,U32,NIL,
        X0,I(SHR,0,3),K(7),B(AND,1,2),K(8),B(ULT,3,4)),
    VC_CASE("align-up low bits",64,U64,NIL,
        X0,K(7),B(ADD,0,1),K(W-7),B(AND,2,3),B(AND,4,1),K(0),B(EQ,5,6)),
    VC_CASE("packed tag",64,U64,NIL,
        X0,I(SHL,0,3),K(5),B(OR,1,2),K(7),B(AND,3,4),B(EQ,5,2)),
    VC_CASE("toggle read-only bit",32,U32,NIL,
        X0,K(4),B(OR,0,1),B(XOR,2,1),B(AND,3,1),K(0),B(EQ,4,5)),
    VC_CASE("page offset",64,U64,NIL,
        X0,K(4095),B(AND,0,1),K(4096),B(ULT,2,3)),
    VC_CASE("bounded relocation no carry",32,R(0,D-65535),R(0,65535),
        X0,Y1,B(CARRY,0,1),K(0),B(EQ,2,3)),
    VC_CASE("high address always wraps",64,R(W-63,W),R(64,128),
        X0,Y1,B(CARRY,0,1),K(1),B(EQ,2,3)),
    VC_CASE("wrapping tick bound",32,R(D-7,D),NIL,
        X0,K(8),B(ADD,0,1),B(ULT,2,1)),
    VC_CASE("underflow to upper page",64,R(0,4095),NIL,
        X0,K(4096),B(SUB,0,1),K(W-4095),B(ULE,3,2)),
    VC_CASE("ELF program header bytes",32,R(0,65535),NIL,
        X0,K(56),B(MUL,0,1),K(3670016),B(ULT,2,3)),
    VC_CASE("complete RGB triples",64,R(0,3074),NIL,
        X0,I(DIV,0,3),K(1024),B(ULE,1,2)),
    VC_CASE("page shift clears flags",64,U64,NIL,
        X0,I(SHL,0,12),K(4095),B(AND,1,2),K(0),B(EQ,3,4)),
    VC_CASE("extract packed byte",32,U32,NIL,
        X0,I(SHL,0,16),I(SHR,1,24),K(256),B(ULT,2,3)),
    VC_CASE("row buffer lower bound",64,R(32,4096),R(4,32),
        X0,Y1,B(MUL,0,1),I(DIV,2,8),K(16),B(ULE,4,3)),

    VC_CASE("word index shr",64,U64,NIL,X0,I(SHR,0,3),B(ULE,1,0)),
    VC_CASE("sign bit magnitude",32,U32,NIL,X0,I(SHR,0,31),B(ULE,1,0)),
    VC_CASE("page base",64,U64,NIL,X0,K(W-4095),B(AND,0,1),B(ULE,2,0)),
    VC_CASE("aligned allocation",64,R(0,W-7),NIL,
        X0,K(7),B(ADD,0,1),K(W-7),B(AND,2,3),B(ULE,0,4)),
    VC_CASE("map round-up",32,R(0,D-4095),NIL,
        X0,K(4095),B(ADD,0,1),K(D-4095),B(AND,2,3),B(ULE,0,4)),
    VC_CASE("undo rol7",32,U32,NIL,X0,I(ROL,0,7),I(ROR,1,7),B(EQ,2,0)),
    VC_CASE("undo ror31",64,U64,NIL,X0,I(ROR,0,31),I(ROL,1,31),B(EQ,2,0)),
    VC_CASE("lower rol17",32,U32,NIL,
        X0,I(SHL,0,17),I(SHR,0,15),B(OR,1,2),I(ROL,0,17),B(EQ,3,4)),
    VC_CASE("swap word halves",64,U64,NIL,
        X0,I(SHL,0,32),I(SHR,0,32),B(OR,1,2),I(ROL,0,32),B(EQ,3,4)),
    VC_CASE("relocation cancellation",64,U64,U64,X0,Y1,B(ADD,0,1),B(SUB,2,1),B(EQ,3,0)),
    VC_CASE("restore stack pointer",32,U32,U32,X0,Y1,B(SUB,0,1),B(ADD,2,1),B(EQ,3,0)),
    VC_CASE("LEA scale",64,U64,NIL,X0,K(8),B(MUL,0,1),I(SHL,0,3),B(EQ,2,3)),
    VC_CASE("high bit multiply",32,U32,NIL,X0,K(1u<<31),B(MUL,0,1),I(SHL,0,31),B(EQ,2,3)),
    VC_CASE("page division",64,U64,NIL,X0,I(DIV,0,4096),I(SHR,0,12),B(EQ,1,2)),
    VC_CASE("recover header count",32,R(0,D/56),NIL,X0,K(56),B(MUL,0,1),I(DIV,2,56),B(EQ,3,0)),
    VC_CASE("recover tuple count",64,R(0,W/24),NIL,X0,K(24),B(MUL,0,1),I(DIV,2,24),B(EQ,3,0)),
    VC_CASE("u32 carry detection",32,U32,U32,X0,Y1,B(ADD,0,1),B(ULT,2,0),B(CARRY,0,1),B(EQ,3,4)),
    VC_CASE("u64 carry detection",64,U64,U64,X0,Y1,B(ADD,0,1),B(ULT,2,0),B(CARRY,0,1),B(EQ,3,4)),
    VC_CASE("u32 overflow guard",32,U32,U32,
        X0,Y1,B(ADD,0,1),B(ULE,0,2),K(D),B(SUB,4,1),B(ULE,0,5),B(EQ,3,6)),
    VC_CASE("u64 overflow guard",64,U64,U64,
        X0,Y1,B(ADD,0,1),B(ULE,0,2),K(W),B(SUB,4,1),B(ULE,0,5),B(EQ,3,6)),

    VC_CASE("full records fit",32,R(1,1000),NIL,X0,I(DIV,0,17),K(17),B(MUL,1,2),B(ULE,3,0)),
    VC_CASE("ceildiv covers payload",64,R(0,255),NIL,
        X0,K(23),B(ADD,0,1),I(DIV,2,24),K(24),B(MUL,3,4),B(ULE,0,5)),
    VC_CASE("packed index roundtrip",32,R(3,200),NIL,X0,I(SHL,0,5),I(SHR,1,5),B(EQ,2,0)),
    VC_CASE("delta coding inverse",64,R(0,31),R(1,60),X0,Y1,B(XOR,0,1),B(XOR,2,1),B(EQ,3,0)),
    VC_CASE("matrix extent transpose",32,R(1,31),R(1,63),X0,Y1,B(MUL,0,1),B(MUL,1,0),B(EQ,2,3)),
    VC_CASE("pointer-delta index",64,R(0,127),R(W-15,W),
        X0,Y1,I(SHL,0,3),B(ADD,2,1),B(SUB,3,1),I(SHR,4,3),B(EQ,5,0)),
    VC_CASE("u8 field reconstruction",32,R(0,255),NIL,
        X0,K(15),B(AND,0,1),I(SHR,0,4),I(SHL,3,4),B(OR,2,4),B(EQ,5,0)),
    VC_CASE("non-power remainder",64,R(W-127,W),NIL,
        X0,I(DIV,0,13),K(13),B(MUL,1,2),B(SUB,0,3),B(ULT,4,2)),
    VC_CASE("rotate high byte down",64,R(0,255),NIL,
        X0,I(ROL,0,56),I(SHR,1,56),B(EQ,2,0)),
    VC_CASE("end-address carry",32,R(D-63,D),R(0,63),
        X0,Y1,B(ADD,0,1),B(ULT,2,1),B(CARRY,0,1),B(EQ,3,4))
};

static const Case bad[] = {
    VC_CASE("tag off by one",64,U64,NIL,X0,K(7),B(AND,0,1),B(ULT,2,1)),
    VC_CASE("strict shr",32,U32,NIL,X0,I(SHR,0,1),B(ULT,1,0)),
    VC_CASE("missing align guard",64,U64,NIL,X0,K(15),B(ADD,0,1),K(W-15),B(AND,2,3),B(ULE,0,4)),
    VC_CASE("strict no carry",32,U32,U32,
        X0,Y1,B(ADD,0,1),B(ULT,0,2),K(D),B(SUB,4,1),B(ULE,0,5),B(EQ,3,6)),
    VC_CASE("lost high bits",64,U64,NIL,X0,K(8),B(MUL,0,1),I(DIV,2,8),B(EQ,3,0)),
    VC_CASE("wrong rotate",64,U64,NIL,X0,I(ROL,0,7),I(ROR,1,8),B(EQ,2,0)),
    VC_CASE("arithmetic shift assumed",32,U32,NIL,X0,I(SHR,0,1),I(SHR,0,31),I(SHR,1,31),B(EQ,2,3)),
    VC_CASE("bad alignment mask",64,U64,NIL,X0,K(W-6),B(AND,0,1),K(7),B(AND,2,3),K(0),B(EQ,4,5)),
    VC_CASE("borrow ignored",32,U32,U32,X0,Y1,B(SUB,0,1),B(ULE,2,0)),
    VC_CASE("overpacked field",32,R(0,511),NIL,X0,I(SHL,0,24),I(SHR,1,24),B(EQ,2,0)),
    VC_CASE("bad record bound",64,R(0,3075),NIL,X0,I(DIV,0,3),K(1024),B(ULE,1,2)),
    VC_CASE("unchecked length add",64,U64,U64,X0,Y1,B(ADD,0,1),B(ULE,0,2)),
    VC_CASE("bad stride",32,R(0,127),NIL,X0,K(13),B(MUL,0,1),I(DIV,2,14),B(EQ,3,0)),
    VC_CASE("byte 73 excluded",32,R(0,255),NIL,X0,K(73),B(EQ,0,1),K(0),B(EQ,2,3)),
    VC_CASE("non-disjoint fields",64,R(0,31),R(0,31),X0,Y1,B(OR,0,1),B(ADD,0,1),B(EQ,2,3))
};
