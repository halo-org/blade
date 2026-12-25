/* Test-only ABI for the Blade functions lowered by test_frontend.py. */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef uint8_t u8;
typedef uint32_t u32;
typedef uint64_t u64;
typedef uint16_t v_u16;
#define SLICE(T) typedef struct { T *ptr; u64 len; } Slice_##T
SLICE(u64);
#define v_u32(n) ((u32)(n))
#define v_u64(n) ((u64)(n))
#define AT(s,i) ((s).ptr[index_of((s).len,(i))])
static u64 index_of(u64 n, u64 i) { assert(i < n); return i; }
#include "translated.h"

static v_Inst code[128];
static v_VC vcs[2];
static u64 proof[4096], work[4096];
static Slice_v_Inst mir={code,128};
static Slice_v_VC goals={vcs,2};
static Slice_u64 cert={proof,4096}, scratch={work,4096};
static u32 pc, header, passed, failed, prefixes;
static FILE *corpus;
static u32 emit(u8 op,u8 ty,u32 a,u32 b) {
    assert(pc<128);
    code[pc]=(v_Inst){op,ty,0,a,b};
    return pc++;
}
static void reset(void) {
    memset(code,0,sizeof code);
    pc=1;
    header=emit(23,0,0,0);
}
static u32 check(u32 kind,u32 site,bool expected) {
    vcs[1]=(v_VC){kind,site,header,code[site].v_a,
                  kind<=4 ? code[site].v_b : kind<=8 ? header : 0};
    memset(work,0xa5,sizeof work);
    u32 n=v_solve(mir,goals,1,cert,scratch);
    if (!!n!=expected) {
        fprintf(stderr,"kind=%u site=%u expected=%d got=%u\n",kind,site,expected,n);
        abort();
    }
    if (corpus) {
        assert(fwrite(code,sizeof code,1,corpus)==1);
        assert(fwrite(vcs,sizeof vcs,1,corpus)==1);
        assert(fwrite(&n,sizeof n,1,corpus)==1);
        assert(fwrite(proof,sizeof(u64),n,corpus)==n);
    }
    if (!n) { ++failed; return 0; }
    ++passed;
    memset(work,0xff,sizeof work);
    assert(v_verify(mir,goals,1,cert,n,scratch));
    for (u32 j=0;j<n;++j) {
        assert(!v_verify(mir,goals,1,cert,j,scratch));
        ++prefixes;
    }
    for (u32 j=0;j<n;j+=4) {
        u64 hold=proof[j]; proof[j]=UINT64_MAX;
        assert(!v_verify(mir,goals,1,cert,n,scratch));
        proof[j]=hold;
    }
    return n;
}
static void logic(void) {
    for (u32 i=1;i<=30;++i) {
        assert(v_klit(i,false)==(UINT64_C(1)<<(i-1)));
        assert(v_klit(i,true)==(UINT64_C(1)<<(i+29)));
    }
    // All two-input Boolean gates, including identities requiring decisions.
    for (u8 left=10;left<=14;++left) for (u8 right=10;right<=14;++right) {
        reset();
        u32 a=emit(1,1,0,0), b=emit(1,1,1,0);
        u32 x=emit(left,1,a,b), y=emit(right,1,b,a);
        u32 same=emit(13,1,x,y);
        bool equal=left==right || (left==12&&right==14) || (left==14&&right==12);
        u32 n=check(10,emit(32,0,same,0),equal);
        if (equal) {
            bool learned=false;
            for (u32 j=0;j<n;j+=4) learned |= proof[j]==6 && proof[j+1]!=0;
            assert(learned);
        }
    }
    reset();
    u32 a=emit(1,1,0,0);
    emit(28,0,a,0);
    check(9,emit(29,0,a,0),true);
    assert(!v_verify(mir,goals,0,cert,4,scratch));
    assert(!v_verify(mir,goals,1,cert,4,(Slice_u64){work,4095}));
    assert(!v_verify(mir,goals,1,cert,UINT32_MAX,scratch));
}
static bool compare(unsigned op, int a, int b) {
    switch (op) {
    case 15: return a<b;
    case 16: return a<=b;
    case 17: return a>b;
    default: return a>=b;
    }
}
static void difference(void) {
    // Three ordered representatives realize every total preorder of x,y,z.
    for (u8 p=15;p<=18;++p) for (u8 q=15;q<=18;++q) for (u8 r=15;r<=18;++r) {
        bool valid=true;
        for (int i=0;i<3;++i) for (int j=0;j<3;++j) for (int k=0;k<3;++k)
            if (compare(p,i,j) && compare(q,j,k) && !compare(r,i,k)) valid=false;
        reset();
        u32 x=emit(1,4,0,0), y=emit(1,4,1,0), z=emit(1,4,2,0);
        emit(28,0,emit(p,1,x,y),0);
        emit(28,0,emit(q,1,y,z),0);
        check(10,emit(32,0,emit(r,1,x,z),0),valid);
    }
    for (u32 strict=0;strict<2;++strict) {
        reset();
        u32 x=emit(1,4,0,0), y=emit(1,4,1,0), z=emit(1,4,2,0);
        emit(28,0,emit(16,1,x,y),0);
        emit(28,0,emit(strict?15:16,1,y,z),0);
        check(10,emit(32,0,emit(15,1,x,z),0),strict);
    }
    reset();
    u32 x=emit(1,4,0,0), c=emit(2,4,5,0), d=emit(2,4,6,0);
    emit(28,0,emit(16,1,x,c),0);
    check(9,emit(29,0,emit(17,1,d,x),0),true);
    code[d].v_a=5;
    check(9,pc-1,false);
}
static void congruence(void) {
    reset();
    u32 x=emit(1,4,0,0), y=emit(1,4,1,0), z=emit(1,4,2,0);
    emit(28,0,emit(13,1,x,y),0);
    emit(28,0,emit(13,1,y,z),0);
    u32 a=emit(3,4,x,y), b=emit(3,4,z,y);
    check(10,emit(32,0,emit(13,1,a,b),0),true);
    code[b].v_op=4;
    check(10,pc-1,false);
    reset();
    u32 array=emit(1,11,0,0), i=emit(1,4,1,0), j=emit(1,4,2,0), value=emit(1,4,3,0);
    u32 premise=emit(13,1,i,j);
    emit(28,0,premise,0);
    code[emit(21,0,array,i)].v_aux=value;
    u32 item=emit(19,4,array,j);
    check(10,emit(32,0,emit(13,1,item,value),0),true);
    code[premise].v_op=14;
    check(10,pc-1,false);
}
static void bits(void) {
    const u64 masks[]={UINT8_MAX,UINT16_MAX,UINT32_MAX,UINT64_MAX};
    for (u8 ty=2;ty<=5;++ty) {
        assert(v_kmask(ty)==masks[ty-2]);
        reset();
        u32 a=emit(1,ty,0,0), b=emit(1,ty,1,0);
        u32 mask=emit(11,ty,a,b), fast=emit(10,ty,a,mask);
        check(10,emit(32,0,emit(13,1,a,fast),0),true);
        code[mask].v_op=12;
        check(10,pc-1,false);
        reset();
        a=emit(1,ty,0,0); b=emit(1,ty,1,0);
        u32 sum=emit(3,ty,a,b), diff=emit(4,ty,sum,b);
        check(10,emit(32,0,emit(13,1,diff,a),0),true);
        code[diff].v_op=3;
        check(10,pc-1,false);
    }
}
static void safety(void) {
    reset();
    u32 x=emit(2,2,254,0), y=emit(2,2,1,0);
    check(1,emit(3,2,x,y),true);
    code[y].v_a=2; check(1,pc-1,false);
    check(3,emit(6,2,x,y),true);
    code[y].v_a=0; check(3,pc-1,false);
    check(4,emit(8,2,x,y),true);
    code[y].v_a=8; check(4,pc-1,false);
    reset();
    u32 base=emit(1,10,0,0), index=emit(1,4,1,0), n=emit(20,4,base,0);
    u32 cond=emit(15,1,index,n);
    emit(28,0,cond,0);
    check(2,emit(19,4,base,index),true);
    code[cond].v_op=16; check(2,pc-1,false);
    code[cond].v_op=15;
    code[cond+1].v_op=24; code[cond+1].v_b=cond+4;
    code[cond+2].v_op=23; header=cond+2;
    check(2,emit(19,4,base,index),true);
    emit(23,0,0,0); emit(25,0,header,0);
    check(2,header+1,false); // path can now bypass the comparison
}
static void induction(void) {
    reset();
    u32 n=emit(1,4,0,0), zero=emit(2,4,0,0), one=emit(2,4,1,0);
    header=emit(23,0,0,0);
    u32 i=emit(26,4,zero,0), inv=emit(16,1,i,n), init=emit(30,0,inv,0);
    u32 rank=emit(4,4,n,i), dec=emit(31,0,rank,0), test=emit(15,1,i,n);
    u32 branch=emit(24,0,test,0);
    emit(23,0,0,0);
    code[i].v_b=emit(3,4,i,one);
    emit(25,0,header,0);
    code[branch].v_b=emit(23,0,0,0);
    check(5,init,true); check(6,init,true); check(7,dec,true); check(8,dec,true);
    u32 bypass=emit(25,0,branch+1,0);
    check(6,init,false); check(8,dec,false);
    code[bypass].v_a=1;
    code[zero].v_a=1; check(5,init,false);
    code[test].v_op=16; check(6,init,false); check(8,dec,false);
}
static void attacks(void) {
    reset();
    u32 x=emit(1,4,0,0), y=emit(1,4,1,0);
    u32 claim=emit(15,1,x,y);
    check(10,emit(32,0,claim,0),false);
    // A clause not justified by RUP, a forged merge and a false cycle all fail.
    u64 bad[]={6,1,0,0,6,0,0,0};
    memcpy(proof,bad,sizeof bad);
    for (u64 op=0;op<=10;++op) for (u64 arg=0;arg<10;++arg) {
        proof[0]=op; proof[1]=arg;
        assert(!v_verify(mir,goals,1,cert,8,scratch));
        proof[1]=UINT64_MAX;
        assert(!v_verify(mir,goals,1,cert,8,scratch));
    }
    vcs[1].v_site=128;
    assert(!v_verify(mir,goals,1,cert,8,scratch));
    reset();
    x=emit(2,1,1,0); y=emit(2,1,0,0);
    // Wrong pivot: resolving x with !y cannot justify the goal. No underflow either.
    check(10,emit(32,0,x,0),true);
    u64 invalid[]={3,x,0,0,3,y,0,0,7,x,0,0};
    memcpy(proof,invalid,sizeof invalid);
    assert(!v_verify(mir,goals,1,cert,12,scratch));
    assert(!v_verify(mir,goals,1,(Slice_u64){proof+8,4},4,scratch));
    reset();
    x=emit(2,1,0,0);
    u32 given=emit(28,0,x,0);
    y=emit(1,1,0,0);
    check(10,emit(32,0,y,0),true);
    u64 resolution[]={1,given,0,0,3,x,0,0,7,x,0,0};
    memcpy(proof,resolution,sizeof resolution);
    assert(v_verify(mir,goals,1,cert,12,scratch));
    code[given].v_op=32;
    assert(!v_verify(mir,goals,1,cert,12,scratch));
}
int main(int argc,char **argv) {
    if (argc==2) { corpus=fopen(argv[1],"wb"); assert(corpus); }
    logic(); difference(); congruence(); bits(); safety(); induction(); attacks();
    if (corpus) assert(!fclose(corpus));
    printf("proved=%u unknown=%u proof_prefixes_rejected=%u\n",passed,failed,prefixes);
}
