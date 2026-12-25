/* No assembler, runtime startup files, ELF headers or linker are inputs. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef uint8_t U8;
typedef uint32_t U32;
typedef uint64_t U64;
enum {
    LINUX=0x400000, HEAD=120, BASE=0x100000, PAGE=4096,
    BOOT=64, LONG=384, TRAP=448, GDT=464, GDTR=488, IDTR=494, IDT=512,
    FILE_END=IDT+PAGE, ROOT=BASE+2*PAGE, PDP=ROOT+PAGE, PD=PDP+PAGE,
    PT=PD+PAGE, STACK=PT+PAGE, TOP=STACK+2*PAGE, VGA=0xb8000
};
#define REQUIRE(p) do { if (!(p)) { fprintf(stderr,"%d: %s\n",__LINE__,#p); exit(1); } } while (0)
#define LE32(x) (U8)(x),(U8)((U32)(x)>>8),(U8)((U32)(x)>>16),(U8)((U32)(x)>>24)
static U8 linux_elf[512], kernel[PAGE+FILE_END];
static FILE *trust;
typedef struct { U8 *p; unsigned base, pc, limit, mode; } Code;
static void put(U8 *p, U64 x, unsigned bytes) {
    for (unsigned i=0;i<bytes;i++) p[i]=(U8)(x>>(8*i));
}
static void save(const char *name, const U8 *p, size_t n) {
    FILE *f=fopen(name,"wb");
    REQUIRE(f && fwrite(p,1,n,f)==n && fclose(f)==0);
}
static void header(U8 *p, U32 entry, unsigned segments) {
    memcpy(p,"\177ELF\2\1\1",7);
    put(p+16,2,2); put(p+18,62,2); put(p+20,1,4);
    put(p+24,entry,8); put(p+32,64,8); put(p+52,64,2);
    put(p+54,56,2); put(p+56,segments,2);
}
static void load(U8 *p, unsigned flags, U32 offset, U32 addr, U32 file, U32 mem) {
    put(p,1,4); put(p+4,flags,4); put(p+8,offset,8);
    put(p+16,addr,8); put(p+24,addr,8); put(p+32,file,8);
    put(p+40,mem,8); put(p+48,PAGE,8);
}
/* No executable byte bypasses this sink. Both the PC and resource ranges
 * are half-open; generic asm has no extra device authority. */
static void site(Code *c, const char *kind, U64 lo, U64 hi, const U8 *p, unsigned n) {
    REQUIRE(n<=15 && c->pc+n<=c->limit);
    unsigned pc=c->base+c->pc;
    fprintf(trust,"%s\t%u\t%x\t%x\t%s\t%llx\t%llx\t",c->base==LINUX?"linux":"kernel",
            c->mode,pc,pc+n,kind,(unsigned long long)lo,(unsigned long long)hi);
    for (unsigned i=0;i<n;i++) fprintf(trust,"%02x",p[i]);
    fputc('\n',trust);
    memcpy(c->p+c->pc,p,n);
    c->pc+=n;
}
#define EFFECT(kind,lo,hi,...) do { const U8 op[]={__VA_ARGS__}; \
    site(c,kind,lo,hi,op,sizeof op); } while (0)
#define ASM(...) EFFECT("asm",0,0,__VA_ARGS__)

/* Return argc plus the initial bytes of argv[1] and envp[0] when present.
 * These independently observable terms test all three entry arguments. */
static void linux_image(void) {
    Code machine={linux_elf,LINUX,HEAD,sizeof linux_elf,64}, *c=&machine;
    ASM(0x31,0xed);
    EFFECT("read-argc",0,8,0x48,0x8b,0x3c,0x24);
    ASM(0x48,0x8d,0x74,0x24,8);
    ASM(0x48,0x8d,0x54,0xfe,8);
    ASM(0xe8,LE32(9));
    ASM(0x89,0xc7);
    ASM(0xb8,LE32(231));
    EFFECT("exit-group",231,232,0x0f,5);
    ASM(0x89,0xf8);
    for (int i=0;i<2;i++) {
        if (i) EFFECT("read-envp",0,8,0x48,0x8b,0x0a);
        else EFFECT("read-argv",8,16,0x48,0x8b,0x4e,8);
        ASM(0x48,0x85,0xc9);
        ASM(0x74,5);
        EFFECT("read-string",0,1,0x0f,0xb6,0x09);
        ASM(1,0xc8);
    }
    ASM(0xc3);
    header(linux_elf,LINUX+HEAD,1);
    load(linux_elf+64,5,0,LINUX,c->pc,c->pc);
    save("startup.elf",linux_elf,c->pc);
}

static void multiboot(U8 *p) {
    U32 magic=0xe85250d6U;
    put(p,magic,4); put(p+8,BOOT,4); put(p+12,0u-magic-BOOT,4);
    /* Address tag makes both the flat and ELF containers load identically. */
    put(p+16,2,2); put(p+20,24,4); put(p+24,BASE,4); put(p+28,BASE,4);
    put(p+32,BASE+FILE_END,4); put(p+36,TOP,4);
    put(p+40,3,2); put(p+44,12,4); put(p+48,BASE+BOOT,4);
    put(p+60,8,4);
}
static void entry_word(Code *c, U32 addr, U32 value) {
    EFFECT("page-write",addr,addr+4,0xc7,5,LE32(addr),LE32(value));
}
static void page(Code *c, U32 addr, unsigned flags, int nx) {
    REQUIRE(!(addr%PAGE) && addr<0x200000 && (!(flags&2) || nx));
    U32 entry=PT+8*(addr/PAGE);
    entry_word(c,entry,addr|flags);
    if (nx) entry_word(c,entry+4,0x80000000u);
}
static void halt(Code *c) {
    EFFECT("halt",0,0,0xf4);
    ASM(0xeb,0xfd);
}
/* Multiboot2 i386 enters with PE on, paging off and flat data segments.
 * The target contract requires PAE, long mode, NX, legacy VGA and COM1. */
static void enter_long_mode(Code *c) {
    EFFECT("interrupts-off",0,0,0xfa);
    ASM(0xfc);
    ASM(0x3d,LE32(0x36d76289));
    ASM(0x74,3);
    halt(c);
    ASM(0xbf,LE32(ROOT));
    ASM(0x31,0xc0);
    ASM(0xb9,LE32(4*PAGE/4));
    EFFECT("page-clear",ROOT,STACK,0xf3,0xab);
    entry_word(c,ROOT,PDP|3);
    entry_word(c,PDP,PD|3);
    entry_word(c,PD,PT|3);
    page(c,BASE,1,0);
    page(c,BASE+PAGE,1,1);
    page(c,VGA,0x1b,1);
    page(c,STACK,3,1);
    page(c,STACK+PAGE,3,1);
    EFFECT("load-gdt",BASE+GDTR,BASE+GDTR+6,0x0f,1,0x15,LE32(BASE+GDTR));
    ASM(0xb8,LE32(0x20));
    EFFECT("set-cr4",4,5,0x0f,0x22,0xe0);
    ASM(0xb8,LE32(ROOT));
    EFFECT("set-cr3",3,4,0x0f,0x22,0xd8);
    ASM(0xb9,LE32(0xc0000080));
    EFFECT("read-efer",0xc0000080,0xc0000081,0x0f,0x32);
    ASM(0x0d,LE32(0x900));
    EFFECT("write-efer",0xc0000080,0xc0000081,0x0f,0x30);
    EFFECT("read-cr0",0,1,0x0f,0x20,0xc0);
    ASM(0x0d,LE32(0x80010000));
    EFFECT("set-cr0",0,1,0x0f,0x22,0xc0);
    EFFECT("far-entry",BASE+LONG,BASE+LONG+1,0xea,LE32(BASE+LONG),8,0);
}
static void kernel_main(Code *c) {
    ASM(0x66,0xb8,16,0);
    EFFECT("set-ds",16,17,0x8e,0xd8);
    EFFECT("set-es",16,17,0x8e,0xc0);
    EFFECT("set-ss",16,17,0x8e,0xd0);
    EFFECT("set-stack",STACK,TOP,0xbc,LE32(TOP));
    U32 delta=IDTR-(c->pc+7);
    EFFECT("load-idt",BASE+IDTR,BASE+IDTR+10,0x0f,1,0x1d,LE32(delta));
    /* Exactly one volatile read and write of a VGA text cell. */
    ASM(0xbb,LE32(VGA));
    EFFECT("mmio-read16",VGA,VGA+2,0x66,0x8b,3);
    ASM(0x66,0x0d,0,7);
    ASM(0xb0,'B');
    EFFECT("mmio-write16",VGA,VGA+2,0x66,0x89,3);
    ASM(0x66,0xba,0xfd,3);
    EFFECT("inb",0x3fd,0x3fe,0xec);
    ASM(0xa8,0x20);
    ASM(0x74,7);
    ASM(0x66,0xba,0xf8,3);
    ASM(0xb0,'B');
    EFFECT("outb",0x3f8,0x3f9,0xee);
    halt(c);
}
static void tables(U8 *p) {
    /* Accessed bits already set: descriptor fetches need no code-page write. */
    put(p+GDT+8,0x00af9b000000ffffULL,8);
    put(p+GDT+16,0x00cf93000000ffffULL,8);
    put(p+GDTR,23,2); put(p+GDTR+2,BASE+GDT,4);
    put(p+IDTR,4095,2); put(p+IDTR+2,BASE+IDT,8);
    for (unsigned i=0;i<256;i++) {
        U8 *gate=p+IDT+i*16;
        put(gate,BASE+TRAP,2); put(gate+2,8,2); gate[5]=0x8e;
        put(gate+6,(BASE+TRAP)>>16,2);
    }
}
static void sections(U32 n32, U32 n64, U32 ntrap) {
    struct Section { const char *name; U32 offset, size, flags, align; };
    const struct Section sec[]={
        {".multiboot2",0,BOOT,2,8}, {".boot32",BOOT,n32,6,16},
        {".text",LONG,n64,6,16}, {".fault",TRAP,ntrap,6,16},
        {".descriptors",GDT,IDT-GDT,2,8}, {".idt",IDT,PAGE,2,16},
        {".paging",ROOT-BASE,STACK-ROOT,3,PAGE}, {".stack",STACK-BASE,TOP-STACK,3,PAGE},
        {".shstrtab",0,0,0,1}
    };
    unsigned count=1+sizeof sec/sizeof *sec, shoff=192, names=shoff+64*count, len=1;
    put(kernel+40,shoff,8); put(kernel+58,64,2); put(kernel+60,count,2); put(kernel+62,count-1,2);
    for (unsigned i=1;i<count;++i) {
        const struct Section *s=&sec[i-1];
        U8 *h=kernel+shoff+i*64;
        unsigned type=s->flags==3?8:s->flags?1:3;
        size_t width=strlen(s->name)+1;
        REQUIRE(names+len+width<=PAGE);
        memcpy(kernel+names+len,s->name,width);
        put(h,len,4); len+=width;
        put(h+4,type,4); put(h+8,s->flags,8);
        put(h+16,type==3?0:BASE+s->offset,8);
        put(h+24,type==3?names:type==8?PAGE+FILE_END:PAGE+s->offset,8);
        put(h+32,type==3?len:s->size,8); put(h+48,s->align,8);
    }
}
static void bare_image(void) {
    U8 *p=kernel+PAGE;
    header(kernel,BASE+BOOT,2);
    load(kernel+64,5,PAGE,BASE,FILE_END,FILE_END);
    load(kernel+120,6,0,ROOT,0,TOP-ROOT);
    multiboot(p); tables(p);
    Code boot={p,BASE,BOOT,LONG,32}, main64={p,BASE,LONG,TRAP,64}, trap={p,BASE,TRAP,GDT,64};
    enter_long_mode(&boot);
    kernel_main(&main64);
    halt(&trap);
    sections(boot.pc-BOOT,main64.pc-LONG,trap.pc-TRAP);
    save("kernel.elf",kernel,sizeof kernel);
    save("kernel.flat",p,FILE_END);
}
int main(void) {
    trust=fopen("trust.tsv","w");
    REQUIRE(trust);
    linux_image();
    bare_image();
    REQUIRE(!ferror(trust) && !fclose(trust));
    return 0;
}
