#include "examples.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Layout out;
static uint8_t image[262144];
static int checks;
#define CHECK(x) do { ++checks; if (!(x)) { \
    fprintf(stderr,"line %d: %s\n",__LINE__,#x); exit(1); \
} } while (0)

static uint64_t get(size_t off, int bytes) {
    CHECK(off+bytes <= out.size);
    uint64_t x = 0;
    while (bytes) x = (x<<8) | image[off+--bytes];
    return x;
}

static void verify_elf(int loads) {
    CHECK(!memcmp(image,"\177ELF\002\001\001",7));
    CHECK(get(16,2) == 2 && get(18,2) == 62);
    CHECK(get(32,8) == 64 && !get(40,8));
    CHECK(get(54,2) == 56 && get(56,2) == (unsigned)loads);
    uint64_t end = 0;
    for (int i = 0; i < loads; ++i) {
        size_t h = 64+56*i;
        CHECK(get(h,4) == 1 && get(h+4,4) == (i ? 6 : 5));
        uint64_t off = get(h+8,8), va = get(h+16,8);
        CHECK(get(h+48,8) == 4096 && off%4096 == va%4096);
        CHECK(va >= end && off+get(h+32,8) <= out.size);
        CHECK(get(h+40,8) >= get(h+32,8));
        end = (va+get(h+40,8)+4095) & ~UINT64_C(4095);
    }
    for (size_t i = 0; i < out.count; ++i) {
        Placement p = out.map[i];
        if (!p.live) { CHECK(!p.address); continue; }
        if (!strcmp(p.def->name,"_start")) CHECK(get(24,8) == p.address);
        size_t h = p.def->section >= DATA ? 120 : 64;
        uint64_t va = get(h+16,8);
        CHECK(p.address % p.def->align == 0);
        CHECK(p.address >= va && p.address+p.def->length <= va+get(h+40,8));
        if (p.def->section == BSS) CHECK(p.file_offset == UINT64_MAX);
        else CHECK(p.file_offset == get(h+8,8)+p.address-va);
    }
}

static void reference(int from, int patch, int to) {
    Placement a = out.map[from], b = out.map[to];
    Reloc r = a.def->relocs[patch];
    uint64_t off = a.file_offset+r.offset, destination = b.address+r.addend;
    if (r.kind == ABS64) CHECK(get(off,8) == destination);
    else CHECK((int64_t)a.address+r.offset+4+(int32_t)get(off,4) == (int64_t)destination);
}

static void dce(void) {
    Module m[3];
    example(m,true);
    CHECK(link_elf(m,3,image,sizeof(image),&out) == OK);
    verify_elf(2);
    CHECK(out.count == 12 && out.live == 8);
    CHECK(out.size == 284 && out.dead_bytes == 80 && out.dead_bss == 8192);
    CHECK(!out.map[2].live && !out.map[5].live && !out.map[10].live && !out.map[11].live);
    reference(0,0,3); reference(0,1,7); reference(0,2,1);
    reference(3,0,6); reference(4,0,9); reference(4,1,8); reference(4,2,8);
    reference(4,3,9); reference(4,4,9); reference(7,0,4);
    /* Removing dead functions and data at the source must not change a
       single byte, including alignment holes, addresses or memory sizes. */
    size_t length = out.size;
    uint8_t original[284];
    memcpy(original,image,length);
    example(m,false);
    memset(image,0xff,length+1);
    CHECK(link_elf(m,3,image,length,&out) == OK);
    CHECK(out.size == length && !memcmp(image,original,length) && image[length] == 0xff);
    CHECK(!out.dead_bytes && !out.dead_bss && out.live == out.count);
    CHECK(link_elf(m,3,image,length-1,&out) == NO_SPACE);
    example(m,true);
    Module reverse[] = {m[2],m[1],m[0]};
    CHECK(link_elf(reverse,3,image,sizeof(image),&out) == OK);
    verify_elf(2);
    run("build/reverse.elf",image,out.size);
}

static void writable(void) {
    static const uint8_t read[] = {0x8b,0x3d,0,0,0,0, 0x83,0xc7,42, 0xb8,60,0,0,0, 0x0f,5};
    Reloc ref = {RIP32,2,"block",8192};
    Symbol symbols[] = {
        {"_start",TEXT,false,1,sizeof(read),read,&ref,1},
        {"block",BSS,true,4096,8196,NULL,NULL,0}
    };
    Module m = {symbols,2};
    CHECK(link_elf(&m,1,image,sizeof(image),&out) == OK);
    verify_elf(2);
    CHECK(!get(120+32,8) && get(120+40,8) == 8196);
    run("build/bss.elf",image,out.size);
    /* Change the last word of a multi-page initialized DATA fragment to
       1 and adjust the add instruction so execution still returns 42. */
    uint8_t data[8196] = {[8192] = 1}, code[sizeof(read)];
    memcpy(code,read,sizeof(read)); code[8] = 41;
    symbols[0].bytes = code;
    symbols[1].section = DATA; symbols[1].bytes = data;
    CHECK(link_elf(&m,1,image,sizeof(image),&out) == OK);
    verify_elf(2);
    CHECK(get(120+32,8) == get(120+40,8));
    run("build/data.elf",image,out.size);
    symbols[1].section = BSS; symbols[1].bytes = NULL;
    symbols[1].length = UINT32_MAX;
    ref.addend = UINT32_MAX-4;
    CHECK(link_elf(&m,1,image,sizeof(image),&out) == OUT_OF_RANGE);
}

static void errors(void) {
    const uint8_t code[16] = {0};
    Reloc sites[] = {{REL32,0,"f",0},{ABS64,8,"f",0}};
    Symbol symbols[] = {
        {"_start",TEXT,false,1,16,code,sites,2},
        {"f",TEXT,true,1,16,code,NULL,0},
        {"f",TEXT,false,1,16,code,NULL,0}
    };
    Module m = {symbols,3};
#define TRY(expected) CHECK(link_elf(&m,1,image,sizeof(image),&out) == (expected))
    TRY(OK);
    verify_elf(1);
    CHECK(out.map[1].live && !out.map[2].live); /* private shadows global */
    symbols[1].local = false; TRY(DUPLICATE); symbols[1].local = true;
    symbols[2].local = true; TRY(DUPLICATE); symbols[2].local = false;
    symbols[0].local = true; TRY(NO_ENTRY); symbols[0].local = false;
    symbols[0].section = RODATA; TRY(NO_ENTRY); symbols[0].section = TEXT;
    symbols[1].section = DATA; TRY(BAD_RELOC); symbols[1].section = TEXT;
    symbols[1].align = 3; TRY(BAD_SYMBOL);
    symbols[1].align = 0; TRY(BAD_SYMBOL); symbols[1].align = 1;
    symbols[1].bytes = NULL; TRY(BAD_SYMBOL); symbols[1].bytes = code;
    symbols[1].section = BSS; TRY(BAD_SYMBOL); symbols[1].section = TEXT;
    symbols[0].relocs = NULL; TRY(BAD_SYMBOL); symbols[0].relocs = sites;
    sites[1].offset = UINT32_MAX; TRY(BAD_RELOC);
    sites[1].offset = 3; TRY(BAD_RELOC); sites[1].offset = 8;
    sites[1].target = "missing"; TRY(UNDEFINED); sites[1].target = "f";
    sites[1].addend = INT64_MIN; TRY(OUT_OF_RANGE); sites[1].addend = 0;
    sites[0].addend = INT64_MAX; TRY(OUT_OF_RANGE);
    sites[0].addend = INT64_MIN; TRY(OUT_OF_RANGE);
    sites[0].addend = INT32_MAX-12; TRY(OK);
    CHECK(get(out.map[0].file_offset,4) == INT32_MAX);
    ++sites[0].addend; TRY(OUT_OF_RANGE);
    sites[0].addend = (int64_t)INT32_MIN-12; TRY(OK);
    CHECK(get(out.map[0].file_offset,4) == UINT32_C(0x80000000));
    --sites[0].addend; TRY(OUT_OF_RANGE);
    m.count = MAX_SYMBOLS+1; TRY(TOO_MANY);
#undef TRY
}

/* A large relocation stream spills the optional index cache. A self-edge
   tests cycle termination without making the entire output unreachable. */
static void many_sites(void) {
    enum { SITES = 20000 };
    static uint8_t bytes[8*SITES];
    static Reloc sites[SITES];
    for (int i = 0; i < SITES; ++i)
        sites[i] = (Reloc){ABS64,8*i,"_start",8*i};
    Symbol start = {"_start",TEXT,false,16,sizeof(bytes),bytes,sites,SITES};
    Module m = {&start,1};
    CHECK(link_elf(&m,1,image,sizeof(image),&out) == OK);
    CHECK(out.live == 1);
    for (int i = 0; i < SITES; ++i) reference(0,i,0);
}

int main(void) {
    dce(); writable(); errors(); many_sites();
    printf("%d checks passed; dead-code-free image is byte-identical\n",checks);
    return 0;
}
