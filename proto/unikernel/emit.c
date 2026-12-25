/* T24's byte encoder and ELF prologue, with T38-style RX / RW PT_LOADs. */
#include "../../test/isa_x86_64/enc/elf64.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    BASE = X_ELF_BASE, PG = 4096, MB = 192, BOOT = 256, LONG = 512,
    GDT = 2048, GDTR = GDT+24, IDTR = GDT+32,
    ROOT = PG, PDPT = 2*PG, PD = 3*PG, LOW = 4*PG, HIGH = 5*PG,
    IDT = 6*PG, STACK = 7*PG, END = STACK+4*PG,
    CODE = 8, DATA = 16, UART = 0x3f8, VGA = 0xb8000
};
#define EFER UINT32_C(0xc0000080)
#define NX (UINT64_C(1)<<63)
#define VA(off) (BASE + (off))
_Static_assert(BASE == 0x400000 && END < (1<<21), "single kernel PT");
static uint8_t image[STACK+PG];
static XFix fix[64];
static FILE *manifest;
static unsigned sites;

static void seek(XCode *c, unsigned pos) {
    if (c->error || c->n > pos || pos > c->cap) abort();
    c->n = pos;
}

/* Each hardware effect is introduced here, together with its exact
   instruction extent and half-open resource interval. No implicit I/O. */
static void axiom(XCode *c, int mode, const char *name, const char *space,
                  uint64_t lo, uint64_t hi, uint64_t bytes, unsigned len) {
    unsigned first = c->n;
    x_put(c,bytes,len);
    fprintf(manifest,"(axiom %s %d 0x%x 0x%x %s 0x%llx 0x%llx)\n",name,mode,
            VA(first),VA(c->n),space,(unsigned long long)lo,(unsigned long long)hi);
    ++sites;
}

#define CPU(mode,name,bytes,len) axiom(c,mode,name,"cpu",0,0,bytes,len)
static void mov32(XCode *c, int reg, uint32_t n) {
    x_imm(c,X_MOV,32,xr(reg),n);
}

/* Multiboot2 i386 entry supplies flat segments, PE=1, PG=0, IF=0.
   No call, push, or stack access before loading SS:RSP in long mode. */
static unsigned protected_mode(XCode *c) {
    const uint32_t magic = 0xe85250d6, length = 40;
    seek(c,MB);
    x_put(c,magic,4);
    x_put(c,0,4);
    x_put(c,length,4);
    x_put(c,0u-magic-length,4);
    x_put(c,3,4); x_put(c,12,4); x_put(c,VA(BOOT),4); x_put(c,0,4);
    x_put(c,0,4); x_put(c,8,4);
    seek(c,BOOT);
    XLabel invalid = {0};
    CPU(32,"cli",0xfa,1);
    x_imm(c,X_CMP,32,xr(X_AX),0x36d76289);
    x_branch(c,X_NE,&invalid,0);
    axiom(c,32,"lgdt","ram",VA(GDTR),VA(GDTR)+6,0x15010full | ((uint64_t)VA(GDTR)<<24),7);
    CPU(32,"read_cr4",0xe0200f,3);
    x_imm(c,X_OR,32,xr(X_AX),1<<5); /* PAE */
    CPU(32,"write_cr4",0xe0220f,3);
    mov32(c,X_AX,VA(ROOT));
    axiom(c,32,"write_cr3","ram",VA(ROOT),VA(IDT),0xd8220f,3);
    mov32(c,X_CX,EFER);
    axiom(c,32,"rdmsr","msr",EFER,EFER+1,0x320f,2);
    x_imm(c,X_OR,32,xr(X_AX),0x900); /* LME + NXE */
    axiom(c,32,"wrmsr","msr",EFER,EFER+1,0x300f,2);
    CPU(32,"read_cr0",0xc0200f,3);
    x_imm(c,X_OR,32,xr(X_AX),0x80010001); /* PG + WP + PE */
    CPU(32,"write_cr0",0xc0220f,3);
    CPU(32,"far64",0xea | ((uint64_t)VA(LONG)<<8) | ((uint64_t)CODE<<40),7);
    x_bind(c,&invalid);
    CPU(32,"hlt",0xf4,1);
    x_branch(c,X_JMP,&invalid,1);
    if (!x_link(c)) abort();
    return c->n - BOOT;
}

static void port(XCode *c, unsigned offset, int value) {
    uint32_t address = UART + offset;
    if (offset > 7) abort();
    mov32(c,X_DX,address);
    if (value >= 0) {
        x_imm(c,X_MOV,8,xr(X_AX),value);
        axiom(c,64,"outb","pio",address,address+1,0xee,1);
    } else axiom(c,64,"inb","pio",address,address+1,0xec,1);
}

static unsigned long_mode(XCode *c, uint32_t *trap) {
    seek(c,LONG);
    XLabel fail = {0}, idle = {0};
    mov32(c,X_AX,DATA);
    CPU(64,"set_ds",0xd88e,2);
    CPU(64,"set_es",0xc08e,2);
    CPU(64,"set_ss",0xd08e,2);
    mov32(c,X_SP,VA(END));
    int32_t disp = (int32_t)IDTR - (int32_t)c->n - 7;
    axiom(c,64,"lidt","ram",VA(IDTR),VA(IDTR)+10,0x1d010full | ((uint64_t)(uint32_t)disp<<24),7);
    /* 115200 8N1, polled mode. Stop rather than hanging on an absent UART. */
    port(c,3,3); port(c,1,0); port(c,3,0x80); port(c,0,1);
    port(c,1,0); port(c,3,3); port(c,2,0xc7); port(c,4,0x0b);
    static const char greeting[] = "Blade\r\n";
    XLabel poll[sizeof greeting] = {0}, ready[sizeof greeting] = {0};
    for (unsigned i = 0; i < sizeof greeting-1; ++i) {
        mov32(c,X_CX,65536);
        x_bind(c,&poll[i]);
        port(c,5,-1);
        x_imm(c,X_TEST,8,xr(X_AX),32);
        x_branch(c,X_NE,&ready[i],1);
        x_unary(c,X_DEC,32,xr(X_CX));
        x_branch(c,X_NE,&poll[i],1);
        x_branch(c,X_JMP,&fail,0);
        x_bind(c,&ready[i]);
        port(c,0,greeting[i]);
    }
    mov32(c,X_DX,VGA);
    axiom(c,64,"vga_write16","mmio",VGA,VGA+2,0x0f4202c766,5);
    axiom(c,64,"vga_read16","mmio",VGA,VGA+2,0x028b66,3);
    x_imm(c,X_CMP,16,xr(X_AX),0xf42);
    x_branch(c,X_NE,&fail,1);
    CPU(64,"sti",0xfb,1);
    x_bind(c,&idle);
    CPU(64,"hlt",0xf4,1);
    x_branch(c,X_JMP,&idle,1);
    /* All 256 gates enter a nonreturning fail-stop stub. */
    x_bind(c,&fail);
    *trap = VA(c->n);
    CPU(64,"cli",0xfa,1);
    CPU(64,"hlt",0xf4,1);
    x_branch(c,X_JMP,&fail,1);
    if (!x_link(c)) abort();
    return c->n - LONG;
}

static void tables(XCode *c, uint32_t trap) {
    seek(c,GDT);
    x_put(c,0,8);
    /* Accessed bits pre-set: GDT lives on the supervisor RX page. */
    x_put(c,0x00af9b000000ffff,8);
    x_put(c,0x00cf93000000ffff,8);
    x_put(c,23,2); x_put(c,VA(GDT),4);
    seek(c,IDTR);
    x_put(c,PG-1,2); x_put(c,VA(IDT),8);
    seek(c,ROOT); x_put(c,VA(PDPT)|3,8);
    seek(c,PDPT); x_put(c,VA(PD)|3,8);
    seek(c,PD); x_put(c,VA(LOW)|3,8);
    seek(c,PD+8*(BASE>>21)); x_put(c,VA(HIGH)|3,8);
    seek(c,LOW+8*(VGA>>12)); x_put(c,NX|VGA|27,8); /* PWT + PCD */
    seek(c,HIGH);
    x_put(c,BASE|1,8);
    for (unsigned i = PG; i < END; i += PG) x_put(c,NX|VA(i)|3,8);
    seek(c,IDT);
    for (int i = 0; i < 256; ++i) {
        x_put(c,trap,2); x_put(c,CODE,2); x_put(c,0x8e00,2);
        x_put(c,trap>>16,2); x_put(c,0,8);
    }
}

static void section(XCode *c, int name, int type, int flags, int off, int n, int align) {
    x_put(c,name,4); x_put(c,type,4); x_put(c,flags,8);
    x_put(c,flags ? VA(off) : 0,8); x_put(c,off,8); x_put(c,n,8);
    x_put(c,0,8); x_put(c,align,8); x_put(c,0,8);
}

static void finish(XCode *c, unsigned boot_len, unsigned code_len) {
    static const char names[] = "\0.multiboot2\0.boot32\0.text\0.gdt\0.pgtables\0.idt\0.stack\0.shstrtab";
    unsigned offsets[9] = {0};
    for (int i = 1; i <= 8; ++i) offsets[i] = offsets[i-1]+strlen(names+offsets[i-1])+1;
    if (c->n != STACK) abort();
    x_bytes(c,names,sizeof names);
    unsigned shoff = (c->n+7)&~7u;
    seek(c,shoff+64);
    section(c,offsets[1],1,2,MB,40,8);
    section(c,offsets[2],1,6,BOOT,boot_len,16);
    section(c,offsets[3],1,6,LONG,code_len,16);
    section(c,offsets[4],1,2,GDT,IDTR+10-GDT,8);
    section(c,offsets[5],1,3,ROOT,5*PG,PG);
    section(c,offsets[6],1,3,IDT,PG,PG);
    section(c,offsets[7],8,3,STACK,END-STACK,PG);
    section(c,offsets[8],3,0,STACK,sizeof names,1);
    if (!x_elf_finish(c)) abort();
    x_le(image+24,VA(BOOT),8);
    x_le(image+40,shoff,8);
    x_le(image+56,2,2); x_le(image+58,64,2); x_le(image+60,9,2); x_le(image+62,8,2);
    x_le(image+96,PG,8); x_le(image+104,PG,8);
    uint8_t *rw = image+X_ELF_HEAD;
    x_le(rw,0x600000001,8); x_le(rw+8,PG,8);
    x_le(rw+16,VA(PG),8); x_le(rw+24,VA(PG),8);
    x_le(rw+32,STACK-PG,8); x_le(rw+40,END-PG,8); x_le(rw+48,PG,8);
}

int main(int argc, char **argv) {
    if (argc != 3 || !strcmp(argv[1],argv[2])) return 2;
    manifest = fopen(argv[2],"w");
    if (!manifest) return 1;
    fprintf(manifest,"(assume multiboot2 flat32 0x%x 0x%x)\n",BASE,VA(END));
    fputs("(assume cpu x86_64 pae nx msr four_levels)\n"
          "(assume uart 16550 0x3f8 0x400)\n"
          "(assume vga text_uc 0xb8000 0xb9000)\n",manifest);
    XCode c = x_elf_begin(image,sizeof image,fix,64);
    uint32_t trap;
    unsigned boot = protected_mode(&c), code = long_mode(&c,&trap);
    tables(&c,trap);
    finish(&c,boot,code);
    if (ferror(manifest) || fclose(manifest)) return 1;
    FILE *out = fopen(argv[1],"wb");
    if (!out || fwrite(image,1,c.n,out) != c.n || fclose(out)) return 1;
    printf("kernel_elf_bytes=%u axiom_sites=%u\n",c.n,sites);
    return 0;
}
