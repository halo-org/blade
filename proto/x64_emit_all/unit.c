#include "examples.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint8_t buf[256], image[IMAGE_CAP];
static XFix fix[4];
static XReloc refs[32];
static XSymbol defs[24];
static XLayout layout;

static XCode fresh(void) {
    return x_init(buf,sizeof buf,fix,4,refs,32,defs,24);
}
static uint64_t le(const uint8_t *p, unsigned n) {
    uint64_t v = 0;
    while (n) v = (v << 8) | p[--n];
    return v;
}

static void encoder(void) {
    XCode c = fresh();
    x_vec(&c,XV_VPMULLD,256,0,0,xr(1),0);
    x_vec(&c,XV_PADDD,0,0,0,xr(1),0);
    x_bswap(&c,64,X_R14);
    assert(!c.error && c.n == 12);
    assert(!memcmp(buf,"\xc4\xe2\x7d\x40\xc1\x66\x0f\xfe\xc1\x49\x0f\xce",12));
    for (int n = 126; n <= 129; ++n) {
        c = fresh();
        XLabel l = {0};
        x_branch(&c,X_NE,&l,1);
        x_put(&c,0,n);
        x_bind(&c,&l);
        assert(x_resolve(&c) == (n <= 127));
        assert(n <= 127 ? buf[1] == n : c.error == X_RANGE);
    }
    c = fresh();
    XLabel l = {0};
    x_branch(&c,X_CALL,&l,0);
    x_function(&c,"_start");
    assert(c.error == X_UNBOUND);
    c = fresh();
    x_bind(&c,&l);
    x_bind(&c,&l);
    assert(c.error == X_DUP);
    c = fresh();
    x_alu(&c,X_MOV,8,X_AH,xr(X_R8),0);
    assert(c.error == X_BAD);
    c = fresh();
    x_vec(&c,XV_VPMULLD,0,0,0,xr(1),0);
    assert(c.error == X_BAD);
    c = fresh();
    x_alu(&c,X_MOV,32,X_AX,xs(X_AX,X_SP,8,0),0);
    assert(c.error == X_BAD);
    c = fresh();
    c.maxref = 0;
    x_call(&c,"missing");
    assert(c.error == X_FULL);
    c = fresh();
    x_put(&c,0,sizeof buf);
    x_simple(&c,X_RET);
    assert(c.error == X_FULL && c.n == sizeof buf);
}

static void fragments(void) {
    XCode c = fresh();
    XModule m[2];
    x_imm(&c,X_MOV,32,xsym("K",4),1234); /* RIP includes trailing immediate */
    x_call(&c,"go");
    x_function(&c,"_start");
    x_define(&c,"K",X_BSS,true,16,32);
    x_call(&c,"unused_import");
    x_function(&c,"dead");
    m[0] = x_module(&c);
    x_simple(&c,X_RET);
    x_function(&c,"go");
    x_put(&c,255,4);
    x_define(&c,"K",X_RODATA,false,4,0);
    m[1] = x_module(&c);
    assert(!c.error && !x_elf(m,2,image,sizeof image,&layout));
    assert(layout.live == 3 && layout.dead_bytes == 9 && layout.count == 5);
    XPlacement *p = layout.map;
    assert(p[1].live && !p[4].live && p[1].address % 16 == 0);
    assert(p[1].file_offset == UINT64_MAX && le(image+152,8) == 0); /* anonymous RW */
    const uint8_t *code = image+p[0].file_offset;
    assert(p[0].address+10+le(code+2,4) == p[1].address+4);
    assert(p[0].address+15+le(code+11,4) == p[3].address);
    size_t exact = layout.size;
    assert(x_elf(m,2,image,exact-1,&layout) == X_NO_SPACE);
    assert(x_elf(m,2,image,exact,&layout) == X_LINK_OK);
    refs[1].target = "K";
    assert(x_elf(m,2,image,sizeof image,&layout) == X_BAD_RELOC);
    refs[1].target = "gone";
    assert(x_elf(m,2,image,sizeof image,&layout) == X_UNDEFINED);
    refs[1].target = "go";
    refs[1].addend = INT64_MIN;
    assert(x_elf(m,2,image,sizeof image,&layout) == X_OUT_OF_RANGE);
    refs[1].addend = INT64_MAX;
    assert(x_elf(m,2,image,sizeof image,&layout) == X_OUT_OF_RANGE);
    refs[1].offset = 3;
    assert(x_elf(m,2,image,sizeof image,&layout) == X_BAD_RELOC);
    refs[1].offset = 11;
    defs[1].local = false;
    assert(x_elf(m,2,image,sizeof image,&layout) == X_DUPLICATE);
    defs[1].align = 3;
    assert(x_elf(m,2,image,sizeof image,&layout) == X_BAD_SYMBOL);
    assert(x_elf(m+1,1,image,sizeof image,&layout) == X_NO_ENTRY);
    m[0].count = X_MAX_SYMBOLS+1;
    assert(x_elf(m,2,image,sizeof image,&layout) == X_TOO_MANY);
}

static void runtime(void) {
    static const unsigned numbers[] = {0,1,3,5,9,11,228,231,257,318};
    XCode c = fresh();
    XModule m = x_linux(&c);
    assert(!c.error && m.count == 13);
    for (unsigned i = 0; i < sizeof numbers/sizeof *numbers; ++i) {
        const XSymbol *s = &m.symbols[i+1];
        const uint8_t *p = s->bytes;
        if (numbers[i] == 9 || numbers[i] == 257) {
            assert(p[0] == 0x4c && p[1] == 0x8b && p[2] == 0xd1); /* r10 <- rcx */
            p += 3;
        }
        assert(p[0] == 0xb8 && le(p+1,4) == numbers[i]);
        assert(le(p+5,2) == 0x050f);
        assert(numbers[i] == 231 ? le(p+7,2) == 0x0b0f : p[7] == 0xc3);
    }
}

static void many_references(void) {
    enum { N = X_MAX_SYMBOLS*4+1 };
    static XReloc list[N];
    static uint8_t storage[N*8], large[N*8+256];
    XCode c = x_init(storage,sizeof storage,NULL,0,list,N,defs,24);
    for (unsigned i = 0; i < N; ++i) x_reloc(&c,X_ABS64,"_start",i);
    x_function(&c,"_start");
    XModule m = x_module(&c);
    assert(!x_elf(&m,1,large,sizeof large,&layout));
    for (unsigned i = 0; i < N; ++i)
        assert(le(large+layout.map[0].file_offset+8*i,8) == layout.map[0].address+i);
    list[N-1].addend = INT64_MIN;
    assert(x_elf(&m,1,large,sizeof large,&layout) == X_OUT_OF_RANGE);
}

int main(void) {
    encoder();
    fragments();
    runtime();
    many_references();
    for (int i = 0; i < N_EXAMPLES; ++i) {
        assert(!build(i,image,&layout));
        unsigned live = 0;
        for (size_t j = 0; j < layout.count; j++)
            if (layout.map[j].live) live |= 1u << layout.map[j].module;
        assert(live == 14 && layout.dead_bytes > 0);
    }
    puts("encoder, relocation, DCE and capacity checks passed");
}
