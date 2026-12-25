/* Native test adapter for the Blade frontend. All frontend logic comes
 * from the Blade sources via test_frontend.py, not the reference parser. */
#include <assert.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>

typedef uint8_t u8;
typedef uint32_t u32;
typedef uint64_t u64;
#define SLICE(T) typedef struct { T *ptr; u64 len; } Slice_##T
SLICE(u8);
SLICE(u32);
#define AT(s,i) ((s).ptr[checked((s).len,(i))])
static u64 checked(u64 size, u64 i) { assert(i < size); return i; }
static Slice_u8 v_mmap(u64 os, u64 n) {
    assert(os == 0);
    void *p=mmap(NULL,n,PROT_READ|PROT_WRITE,MAP_ANONYMOUS|MAP_PRIVATE,-1,0);
    return p==MAP_FAILED ? (Slice_u8){0} : (Slice_u8){p,n};
}
#include "translated.h"

static void limits(void) {
    for (unsigned i=0; i<66; ++i) {
        u64 n=0;
        while (n<10 && v_Heads.ptr[10*i+n]!=' ') ++n;
        assert(v_keyword(v_Heads,10*i,10*i+n)==(i==65 ? v_TokInv : i));
    }
    Slice_u32 actions={(u32[3550]){0},3550}, columns={(u32[73]){0},73};
    v_predict(actions,columns);
    for (unsigned state=0; state+1<v_Row.len/2; ++state) for (unsigned k=0; k<v_BadToken; ++k) {
        uint16_t expected;
        assert(fread(&expected,2,1,stdin)==1 && v_transition(actions,columns,state,k)==expected);
    }
    assert(fgetc(stdin)==EOF);
    v_Arena a={0}; v_Span span={0}; v_Pool pool={0};
    assert(v_arena_map(0,&a,0)==v_Invalid);
    assert(v_arena_map(0,&a,4096)==v_Ok);
    assert(v_arena_take(&a,1,3,&span)==v_Invalid);
    assert(v_arena_take(&a,3,1,&span)==v_Ok && !span.v_offset);
    assert(v_arena_take(&a,12,8,&span)==v_Ok && span.v_offset==8);
    assert(v_arena_take(&a,UINT64_MAX,1,&span)==v_Oom && a.v_used==20 && span.v_size==12);
    assert(v_pool_init(&a,&pool,20,UINT64_MAX)==v_Oom && a.v_used==20);
    assert(v_pool_init(&a,&pool,20,200)==v_Ok);
    for (unsigned i=0; i<200; ++i) {
        assert(v_pool_push(&pool,&span)==v_Ok);
        assert(span.v_offset==24+i*20 && span.v_size==20);
    }
    assert(v_pool_push(&pool,&span)==v_Oom && pool.v_count==200 && span.v_offset==4004);
    assert(v_arena_take(&a,72,1,&span)==v_Ok && a.v_used==4096);
    assert(v_arena_take(&a,1,1,&span)==v_Oom && a.v_used==4096);
    assert(!munmap(a.v_data.ptr,a.v_data.len));
}

static u8 input[1<<20];
int main(int argc, char **argv) {
    assert(argc==3);
    if (!strcmp(argv[1],"limits")) { limits(); return 0; }
    size_t n=fread(input,1,sizeof input,stdin);
    assert(feof(stdin) && !ferror(stdin));
    v_Arena a={0}; v_Pool ts={0}, ns={0}; v_Span bytes={0};
    assert(v_arena_map(0,&a,560*(n+1)+4096)==v_Ok);
    assert(v_pool_init(&a,&ts,sizeof(v_Token),n+1)==v_Ok);
    assert(v_pool_init(&a,&ns,sizeof(v_Node),n+1)==v_Ok);
    assert(v_arena_take(&a,520*n+2048,1,&bytes)==v_Ok);
    Slice_u8 source={input,n}, out={a.v_data.ptr+bytes.v_offset,bytes.v_size};
    Slice_v_Token tokens={(v_Token *)(a.v_data.ptr+ts.v_offset),ts.v_capacity};
    Slice_v_Node nodes={(v_Node *)(a.v_data.ptr+ns.v_offset),ns.v_capacity};
    int status=1;
    tokens.len=v_lex(source,tokens);
    if (!tokens.len) goto done;
    nodes.len=v_parse(tokens,nodes);
    if (!nodes.len) goto done;
    assert(nodes.ptr[0].v_end==nodes.len);
    for (unsigned i=0; i<nodes.len; ++i) {
        v_Node node=nodes.ptr[i];
        assert(node.v_end>i && node.v_end<=nodes.len);
        assert(node.v_start+node.v_size<=n);
    }
    bool audit=!strcmp(argv[1],"audit");
    u64 written=audit ? v_audit(source,nodes,out) : v_fmt(source,nodes,out);
    assert(audit || written);
    assert(fwrite(out.ptr,1,written,stdout)==written);
    /* Decreasing each capacity below its actual usage must fail. */
    if (written) {
        out.len=written-1;
        assert(!(audit ? v_audit(source,nodes,out) : v_fmt(source,nodes,out)));
    }
    nodes.len--;
    assert(!v_parse(tokens,nodes));
    tokens.len--;
    assert(!v_lex(source,tokens));
    status=0;
done:
    assert(!munmap(a.v_data.ptr,a.v_data.len));
    return status;
}
