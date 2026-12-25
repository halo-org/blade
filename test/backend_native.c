/* Test adapter: only the MIR inputs, negative mutations and native oracles
 * live here. All optimization, code generation and validation is Blade. */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
typedef uint64_t u64;
typedef uint32_t u32;
#define v_u64(x) ((u64)(x))
typedef unsigned char u8;
typedef struct { u8 v_op,v_ty; uint16_t v_aux; uint32_t v_a,v_b; } v_Inst;
_Static_assert(sizeof(v_Inst)==12,"P1_08 Inst");
#define SLICE(T) typedef struct { T *ptr; u64 len; } Slice_##T
SLICE(u8);
SLICE(v_Inst);
static u64 index_of(u64 n,u64 i) { assert(i<n); return i; }
#define AT(s,i) ((s).ptr[index_of((s).len,(i))])
#include "backend.h"

static v_Inst code[4][257];
static v_Step plan[4][257];
static v_Proc funcs[4];
static Slice_v_Proc fs = {funcs,0};
static u8 data[65536], proof[131072];
static v_Buffer out = {{data,sizeof data},0,0}, cert = {{proof,sizeof proof},0,0};
static unsigned validated, mutations, executed;
static void init(unsigned n) {
    fs.len=n;
    for (unsigned i=0;i<n;++i)
        funcs[i]=(v_Proc){.v_code={code[i],257},.v_plan={plan[i],257},.v_node=10+i,
                          .v_end=1,.v_verified=true};
}
static void row(unsigned id,unsigned op,unsigned ty,unsigned aux,unsigned a,unsigned b) {
    code[id][funcs[id].v_end++]=(v_Inst){op,ty,aux,a,b};
}
#define OP(op,a,b) row(0,op,5,0,a,b)
static void build(bool release) {
    u64 status=v_backend(fs,0,release,&out,&cert);
    if(status) fprintf(stderr,"backend status %lu case %u\n",status,validated);
    assert(!status && out.v_used && cert.v_used);
    ++validated;
}
static u64 invoke(u64 a,u64 b) {
    void *p=mmap(NULL,out.v_used,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    assert(p!=MAP_FAILED);
    memcpy(p,data,out.v_used);
    assert(!mprotect(p,out.v_used,PROT_READ|PROT_EXEC));
    u64 (*fn)(u64,u64)=(void *)((u8*)p+funcs[0].v_base);
    u64 answer=fn(a,b);
    assert(!munmap(p,out.v_used));
    ++executed;
    return answer;
}
static void reject_changes(void) {
    for(u64 i=0;i<out.v_used;++i) {
        data[i]^=1;
        assert(!v_image_proof(fs,0,&out));
        data[i]^=1;
        ++mutations;
    }
    for(u64 i=0;i<cert.v_used;++i) {
        proof[i]^=1;
        assert(!v_replay_image(fs,0,&out,&cert));
        proof[i]^=1;
        ++mutations;
    }
    assert(v_replay_image(fs,0,&out,&cert));
}
static void arithmetic(bool release) {
    init(1);
    OP(1,0,0); OP(2,8,0); OP(5,1,2); OP(2,2,0); OP(2,3,0); OP(5,4,5);
    OP(3,3,6); OP(3,3,6); OP(2,123,0); OP(27,8,0);
    build(release);
    if(release) {
        assert(plan[0][3].v_op==34 && plan[0][6].v_op==2);
        assert(plan[0][8].v_root==7 && !plan[0][9].v_live);
        assert(plan[0][1].v_loc>=8);
        ++plan[0][3].v_imm;
        assert(!v_image_proof(fs,0,&out));
        --plan[0][3].v_imm;
    }
    assert(invoke(19,0)==158);
    reject_changes();
    FILE *f=fopen(release?"release":"dev","wb");
    assert(f && fwrite(data,1,out.v_used,f)==out.v_used && !fclose(f));
    const u64 expected[]={44,38,123,13,2,328,5,1,43,42,0,1,0,0,1,1};
    for(unsigned i=3;i<=18;++i) {
        init(1); OP(1,0,0); OP(1,1,0); OP(i,1,2); OP(27,3,0);
        build(release);
        assert(invoke(41,3)==expected[i-3]);
    }
}
static void loop(bool release) {
    init(1);
    OP(1,0,0); OP(2,0,0); OP(25,4,0); OP(23,0,0); OP(26,2,10); OP(26,2,11);
    OP(15,5,1); OP(24,7,13); OP(2,1,0); OP(3,5,9); OP(3,6,10); OP(25,4,0);
    OP(23,0,0); OP(27,6,0);
    build(release);
    assert(plan[0][9].v_lift==release);
    for(u64 n=0;n<64;++n) assert(invoke(n,0)==n*(n+1)/2);
    reject_changes();
}
static void calls(bool release) {
    init(3);
    OP(1,0,0); OP(1,1,0); OP(33,1,0); OP(33,2,0); row(0,22,5,2,11,3); OP(27,5,0);
    row(1,1,5,0,0,0); row(1,1,5,0,1,0); row(1,4,5,0,1,2); row(1,27,5,0,3,0);
    row(2,2,5,0,23,0); row(2,27,5,0,1,0);
    build(release);
    assert(!funcs[2].v_live && funcs[1].v_live!=release);
    assert(invoke(99,25)==74);
    reject_changes();
}
static void six_args(bool release) {
    init(2);
    for(unsigned i=0;i<6;++i) {
        OP(2,i+1,0);
        row(1,1,5,0,i,0);
    }
    for(unsigned i=0;i<6;++i) OP(33,i+1,0);
    row(0,22,5,6,11,7); OP(27,13,0);
    for(unsigned i=0;i<5;++i) row(1,3,5,0,i?6+i:1,i+2);
    row(1,27,5,0,11,0);
    build(release);
    assert(invoke(0,0)==21);
    reject_changes();
}
static void requires_guard(bool release) {
    init(1);
    OP(1,0,0); OP(2,512,0); OP(15,1,2); OP(28,3,0); OP(27,1,0);
    build(release);
    assert(invoke(47,0)==47);
    reject_changes();
}
static void memory(bool release) {
    for(unsigned ty=2;ty<=5;++ty) {
        init(1);
        row(0,1,11,0,0,0); OP(2,1,0); row(0,19,ty,0,1,2);
        row(0,3,ty,0,3,2); row(0,21,0,4,1,2); OP(20,1,0); OP(3,4,6); OP(27,7,0);
        build(release);
        u64 array[4]={0};
        size_t stride=1u<<(ty-2);
        ((u8*)array)[stride]=17;
        assert(invoke((u64)array,4)==22 && ((u8*)array)[stride]==18);
        if(ty==2) reject_changes();
    }
}
static void spills(void) {
    init(1);
    OP(1,0,0);
    for(unsigned i=1;i<=8;++i) OP(2,i,0);
    for(unsigned i=0;i<8;++i) OP(3,i?9+i:1,i+2);
    OP(27,17,0);
    build(true);
    assert(!plan[0][6].v_loc && invoke(19,0)==55);
    u64 loc=plan[0][2].v_loc;
    plan[0][2].v_loc=plan[0][1].v_loc;
    assert(!v_image_proof(fs,0,&out));
    plan[0][2].v_loc=loc;
    funcs[0].v_verified=false;
    assert(v_backend(fs,0,true,&out,&cert)==7);
    funcs[0].v_verified=true;
    out.v_data.len=140;
    assert(v_backend(fs,0,false,&out,&cert)==7);
    out.v_data.len=sizeof data;
    cert.v_data.len=17;
    assert(v_backend(fs,0,true,&out,&cert)==8);
    cert.v_data.len=sizeof proof;
}
static void vector_add(bool avx) {
    /* Native packed dword execution. Inputs and output are unaligned-safe. */
    u32 a[8], b[8];
    for(u32 i=0;i<8;++i) { a[i]=i; b[i]=2*i+3; }
    out.v_used=0; out.v_error=false;
    v_le(&out,avx?0x0e6ffec5076ffec5UL:0x0e6f0ff3076f0ff3UL,8);
    assert(v_simd(&out,avx,254,0,0,1));
    v_le(&out,avx?0x077ffec5:0x077f0ff3,4);
    if(avx) v_le(&out,0x77f8c5,3);
    v_byte(&out,195);
    funcs[0].v_base=0;
    invoke((u64)a,(u64)b);
    for(u32 i=0;i<8;++i) assert(a[i]==(avx||i<4?3*i+3:i));
}
static void vectors(void) {
    out.v_used=0; out.v_error=false;
    assert(v_simd(&out,false,254,0,0,1));
    assert(v_simd(&out,true,254,0,1,2));
    assert(v_simd(&out,false,239,9,9,8));
    assert(v_simd(&out,true,250,10,9,8));
    const u8 bytes[]={0x66,0x0f,0xfe,0xc1, 0xc4,0xe1,0x75,0xfe,0xc2,
                      0x66,0x45,0x0f,0xef,0xc8, 0xc4,0x41,0x35,0xfa,0xd0};
    assert(out.v_used==sizeof bytes && !memcmp(bytes,data,sizeof bytes));
    assert(!v_simd(&out,false,254,0,1,2));
    assert(!v_simd(&out,true,254,16,0,1));
}
static void patch_bounds(void) {
    u8 storage[4]={0};
    v_Buffer b={{storage,sizeof storage},sizeof storage,false};
    v_patch(&b,2,0xfedc,2);
    assert(!b.v_error && b.v_used==4 && storage[2]==0xdc && storage[3]==0xfe);
    v_patch(&b,3,0,2);
    assert(b.v_error && b.v_used==4 && storage[3]==0xfe);
    b.v_error=false;
    v_patch(&b,UINT64_MAX,0,2);
    assert(b.v_error && b.v_used==4 && storage[0]==0);
}
int main(void) {
    patch_bounds();
    for(unsigned mode=0;mode<2;++mode) {
        arithmetic(mode); loop(mode); calls(mode); six_args(mode); requires_guard(mode); memory(mode);
    }
    spills(); vectors(); vector_add(false); vector_add(true);
    printf("validated_images=%u native_calls=%u byte_mutations_rejected=%u\n",validated,executed,mutations);
    return 0;
}
