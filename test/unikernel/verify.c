/* Independent byte-level checks. This hosted model never executes
   privileged instructions and does not claim a physical machine boot. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { BASE=0x400000, PAGE=4096, UART=0x3f8, VGA=0xb8000,
       BOOT=256, LONG=512, SHSTR=7*PAGE, MAX_IMAGE=32768 };
#define NX (UINT64_C(1)<<63)
#define EFER UINT32_C(0xc0000080)
static uint8_t image[MAX_IMAGE];
static char trust[8192], report[8192];
static unsigned size, checks, trap, boot_end, long_end;
static const char *failure;

/* A named invariant counts once, not once per page, instruction or poll. */
#define REQUIRE(name, expr) do { \
    static int counted; \
    if (!(expr)) { failure=(name); return 0; } \
    if (!counted) { ++checks; counted=1; } \
} while (0)

static unsigned read_file(const char *path, void *data, unsigned capacity) {
    FILE *f=fopen(path,"rb");
    if (!f) return 0;
    size_t n=fread(data,1,capacity,f);
    int bad=ferror(f) || n==capacity;
    if (fclose(f) || bad) return 0;
    return (unsigned)n;
}

static uint64_t le(unsigned off, unsigned bytes) {
    uint64_t value=0;
    for (unsigned i=0; i<bytes; ++i) value|=(uint64_t)image[off+i]<<(8*i);
    return value;
}

static int headers(void) {
    REQUIRE("readelf header",strstr(report,"ELF64") && strstr(report,"0x400100"));
    const char *first=strstr(report,"LOAD ");
    const char *second=first ? strstr(first+5,"LOAD ") : NULL;
    REQUIRE("no OS loader",second && !strstr(second+5,"LOAD ") &&
            !strstr(report,"INTERP") && !strstr(report,"DYNAMIC"));
    REQUIRE("ELF64 little endian",le(0,8)==0x010102464c457f && !le(8,8));
    REQUIRE("ET_EXEC x86_64",le(16,8)==0x1003e0002 && !le(48,4));
    REQUIRE("ELF table dimensions",le(52,2)==64 && le(54,2)==56 && le(56,2)==2 &&
            le(58,2)==64 && le(60,2)==9 && le(62,2)==8);
    unsigned sh=SHSTR+64;
    REQUIRE("ELF offsets",le(24,8)==BASE+BOOT && le(32,8)==64 && le(40,8)==sh && size==sh+9*64);
    for (unsigned i=0; i<2; ++i) {
        unsigned h=64+i*56, off=i*PAGE;
        REQUIRE("load segments",le(h,4)==1 && le(h+8,8)==off && le(h+16,8)==BASE+off &&
                le(h+24,8)==BASE+off && le(h+48,8)==PAGE);
    }
    REQUIRE("RX segment",le(68,4)==5 && le(96,8)==PAGE && le(104,8)==PAGE);
    REQUIRE("RW and zero fill",le(124,4)==6 && le(152,8)==6*PAGE && le(160,8)==10*PAGE);
    for (unsigned i=0; i<64; ++i) REQUIRE("null section",!image[sh+i]);
    static const char names[]="\0.multiboot2\0.boot32\0.text\0.gdt\0.pgtables\0.idt\0.stack\0.shstrtab";
    REQUIRE("section strings",sizeof names==64 && !memcmp(image+SHSTR,names,sizeof names));
    const unsigned pos[]={192,BOOT,LONG,2048,PAGE,6*PAGE,7*PAGE,11*PAGE};
    const unsigned flag[]={2,6,6,2,3,3,3};
    const unsigned align[]={8,16,16,8,PAGE,PAGE,PAGE};
    unsigned key=1;
    for (unsigned i=0; i<7; ++i) {
        unsigned h=sh+64*(i+1);
        REQUIRE("section names",le(h,4)==key);
        key+=(unsigned)strlen(names+key)+1;
        REQUIRE("section addresses",le(h+16,8)==BASE+pos[i] && le(h+24,8)==pos[i] &&
                le(h+48,8)==align[i] && !(pos[i]%align[i]));
        REQUIRE("section flags",le(h+8,8)==flag[i] && le(h+4,4)==(i==6 ? 8u : 1u));
        uint64_t n=le(h+32,8);
        REQUIRE("disjoint sections",n && n<=pos[i+1]-pos[i]);
        if (i==1) boot_end=BOOT+(unsigned)n;
        if (i==2) long_end=LONG+(unsigned)n;
        if (i>=4) REQUIRE("physical extents",n==pos[i+1]-pos[i]);
    }
    unsigned h=sh+8*64;
    REQUIRE("string table descriptor",le(h,4)==key && le(h+4,4)==3 && !le(h+8,8) &&
            !le(h+16,8) && le(h+24,8)==SHSTR && le(h+32,8)==64);
    unsigned mb=pos[0];
    REQUIRE("MB2 discovery window",!(mb%8) && mb+le(mb+8,4)<=32768);
    REQUIRE("MB2 header",le(mb,4)==0xe85250d6 && !le(mb+4,4) && le(mb+8,4)==40 && le(sh+96,8)==40);
    REQUIRE("MB2 checksum",(uint32_t)(le(mb,4)+le(mb+4,4)+le(mb+8,4)+le(mb+12,4))==0);
    REQUIRE("MB2 entry tag",le(mb+16,4)==3 && le(mb+20,4)==12 && le(mb+24,4)==BASE+BOOT && !le(mb+28,4));
    REQUIRE("MB2 end tag",!le(mb+32,4) && le(mb+36,4)==8);
    return 1;
}

/* Traverse all 512 slots of every reached table, including empty slots
   outside the expected mappings. Reject sharing, cycles and extra aliases. */
static unsigned visited, mapped;
static int walk(uint64_t addr, unsigned level, uint64_t prefix) {
    REQUIRE("table ownership",addr>=BASE+PAGE && addr<BASE+6*PAGE && !(addr%PAGE));
    unsigned off=(unsigned)addr-BASE, bit=1u<<(off/PAGE);
    REQUIRE("unique tables",!(visited & bit));
    visited|=bit;
    for (unsigned i=0; i<512; ++i) {
        uint64_t entry=le(off+8*i,8);
        if (!entry) continue;
        uint64_t va=prefix | ((uint64_t)i << (12+9*(level-1)));
        uint64_t flags=entry & (NX|4095);
        if (level>1) {
            REQUIRE("present supervisor table",flags==3);
            if (!walk(entry-3,level-1,va)) return 0;
        } else {
            REQUIRE("leaf identity mapping",entry-flags==va);
            REQUIRE("hardware and image ranges",va==VGA || (va>=BASE && va<BASE+11*PAGE));
            REQUIRE("exact supervisor W^X",flags==(va==VGA ? NX|27 : va==BASE ? 1 : NX|3));
            mapped|=1u<<(va==VGA ? 11 : (unsigned)(va-BASE)/PAGE);
        }
    }
    return 1;
}

static int tables(void) {
    visited=mapped=0;
    if (!walk(BASE+PAGE,4,0)) return 0;
    REQUIRE("complete four-level traversal",visited==0x3e && mapped==0xfff);
    REQUIRE("GDTR",le(0x818,2)==23 && le(0x81a,4)==BASE+0x800);
    REQUIRE("GDT selectors and accessed bits",!le(0x800,8) &&
            le(0x808,8)==0x00af9b000000ffff && le(0x810,8)==0x00cf93000000ffff);
    REQUIRE("IDTR",le(0x820,2)==4095 && le(0x822,8)==BASE+6*PAGE);
    for (unsigned i=0; i<256; ++i) {
        unsigned gate=6*PAGE+16*i;
        REQUIRE("uniform IDT gates",!memcmp(image+gate,image+6*PAGE,16));
        REQUIRE("DPL0 interrupt gates",le(gate+2,2)==8 && le(gate+4,2)==0x8e00 && !le(gate+8,8));
    }
    trap=(unsigned)(le(6*PAGE,2)|(le(6*PAGE+6,2)<<16))-BASE;
    REQUIRE("fail-stop stub",trap>=LONG && trap<=long_end-4 && le(trap,4)==0xfcebf4fa);
    return 1;
}

/* Independent contracts for the privileged instruction encodings. */
enum Operation {
    plain, cli, sti, hlt, read_cr4, write_cr4, write_cr3, read_cr0, write_cr0,
    rdmsr, wrmsr, far64, lgdt, lidt, set_ds, set_es, set_ss, outb, inb,
    vga_write16, vga_read16, OP_COUNT
};
typedef struct {
    const char *name, *mnemonic, *bytes, *space;
    unsigned len, lo, hi;
} Effect;
#define EFFECT(op,mn,bytes,space,x,y) [op]={#op,mn,bytes,space,sizeof(bytes)-1,x,y}
#define CPU(op,mn,bytes) EFFECT(op,mn,bytes,"cpu",0,0)
static const Effect effects[OP_COUNT]={
    CPU(cli,"cli","\xfa"), CPU(sti,"sti","\xfb"), CPU(hlt,"hlt","\xf4"),
    CPU(read_cr4,"mov","\x0f\x20\xe0"), CPU(write_cr4,"mov","\x0f\x22\xe0"),
    EFFECT(write_cr3,"mov","\x0f\x22\xd8","ram",BASE+PAGE,BASE+6*PAGE),
    CPU(read_cr0,"mov","\x0f\x20\xc0"), CPU(write_cr0,"mov","\x0f\x22\xc0"),
    EFFECT(rdmsr,"rdmsr","\x0f\x32","msr",EFER,EFER+1),
    EFFECT(wrmsr,"wrmsr","\x0f\x30","msr",EFER,EFER+1),
    CPU(far64,"jmp","\xea\0\2\x40\0\x08\0"),
    EFFECT(lgdt,"lgdt","\x0f\x01\x15\x18\x08\x40\0","ram",BASE+0x818,BASE+0x81e),
    EFFECT(lidt,"lidt","\x0f\x01\x1d\x09\x06\0\0","ram",BASE+0x820,BASE+0x82a),
    CPU(set_ds,"mov","\x8e\xd8"), CPU(set_es,"mov","\x8e\xc0"), CPU(set_ss,"mov","\x8e\xd0"),
    EFFECT(outb,"out","\xee","pio",0,0), EFFECT(inb,"in","\xec","pio",0,0),
    EFFECT(vga_write16,"mov","\x66\xc7\x02\x42\x0f","mmio",VGA,VGA+2),
    EFFECT(vga_read16,"mov","\x66\x8b\x02","mmio",VGA,VGA+2)
};

typedef struct { unsigned n, op, port; } Instruction;
static Instruction code[PAGE];
static unsigned sites, kinds;
static const char *record;

static int ordinary(unsigned pc, unsigned n) {
    unsigned first=image[pc], pair=(unsigned)le(pc,2);
    switch (n) {
    case 2: return first==0xb0 || first==0x75 || first==0xeb || pair==0xc9ff;
    case 3: return pair==0xc883 || pair==0xc0f6;
    case 5: return first==0xb8 || first==0xb9 || first==0xba || first==0xbc ||
                   first==0xe9 || le(pc,3)==0xf88166;
    case 6: return pair==0xf881 || pair==0x850f || pair==0xc881;
    default: return 0;
    }
}

static int audit_section(FILE *dump, unsigned start, unsigned end, unsigned mode) {
    char line[256];
    unsigned pc=start, port=0;
    rewind(dump);
    while (fgets(line,sizeof line,dump)) {
        char *s;
        unsigned long address=strtoul(line,&s,16);
        if (s==line || *s!=':') continue;
        REQUIRE("contiguous instruction addresses",address==BASE+pc && s[1]=='\t');
        s+=2;
        unsigned n=0;
        while (*s==' ') ++s;
        while (*s && *s!='\t') {
            char *next;
            unsigned long value=strtoul(s,&next,16);
            REQUIRE("objdump bytes match image",next==s+2 && pc+n<end && image[pc+n]==value);
            ++n;
            s=next;
            while (*s==' ') ++s;
        }
        REQUIRE("instruction extent",*s=='\t' && n && n<=7);
        ++s;
        unsigned op=plain;
        for (unsigned i=1; i<OP_COUNT; ++i)
            if (effects[i].len==n && !memcmp(effects[i].bytes,image+pc,n)) op=i;
        if (op==plain) {
            REQUIRE("ordinary whitelist",ordinary(pc,n));
            if (image[pc]==0xba) port=(unsigned)le(pc+1,4);
        } else {
            const Effect *e=&effects[op];
            REQUIRE("privileged instruction disassembly",!strncmp(s,e->mnemonic,strlen(e->mnemonic)));
            unsigned lo=e->lo, hi=e->hi;
            if (op==inb || op==outb) { lo=port; hi=port+1; }
            char expected[160];
            int header=snprintf(expected,sizeof expected,"(axiom %s %u 0x%x 0x%x ",
                                e->name,mode,BASE+pc,BASE+pc+n);
            REQUIRE("effect span and mode",header>0 && (unsigned)header<sizeof expected &&
                    !strncmp(record,expected,(size_t)header));
            record+=header;
            int span=snprintf(expected,sizeof expected,"%s 0x%x 0x%x)\n",e->space,lo,hi);
            REQUIRE("resource interval",span>0 && (unsigned)span<sizeof expected &&
                    !strncmp(record,expected,(size_t)span));
            record+=span;
            kinds|=1u<<op;
            ++sites;
        }
        REQUIRE("unique instruction sites",!code[pc].n);
        code[pc]=(Instruction){n,op,port};
        pc+=n;
    }
    REQUIRE("complete disassembly",!ferror(dump) && pc==end);
    return 1;
}

static int audit(FILE *boot, FILE *text) {
    static const char boundary[]=
        "(assume multiboot2 flat32 0x400000 0x40b000)\n"
        "(assume cpu x86_64 pae nx msr four_levels)\n"
        "(assume uart 16550 0x3f8 0x400)\n"
        "(assume vga text_uc 0xb8000 0xb9000)\n";
    REQUIRE("platform boundary",!strncmp(trust,boundary,sizeof boundary-1));
    record=trust+sizeof boundary-1;
    memset(code,0,sizeof code);
    sites=kinds=0;
    if (!audit_section(boot,BOOT,boot_end,32) || !audit_section(text,LONG,long_end,64)) return 0;
    REQUIRE("no missing or extra effects",!*record && sites==43);
    REQUIRE("all hardware axiom kinds",kinds==(1u<<OP_COUNT)-2);
    return 1;
}

typedef struct { unsigned pc, enabled, writes[15], count, polls, vga; } Trace;
enum Scenario { NORMAL, BAD_MAGIC, STALLED, FAULT };

static int simulate(enum Scenario scenario, Trace *t) {
    unsigned pc=BOOT, eax=scenario==BAD_MAGIC ? 0 : 0x36d76289, ecx=0, edx=0, esp=0;
    unsigned cr0=1, cr3=0, cr4=0, efer=0, gdt=0, idt=0, segments=0, wide=0, zero=0;
    *t=(Trace){0};
    for (unsigned ticks=0; ticks<500000; ++ticks) {
        REQUIRE("instruction boundary",pc<PAGE && code[pc].n);
        Instruction ins=code[pc];
        unsigned next=pc+ins.n;
        unsigned imm=(unsigned)le(pc+1,ins.n-1);
        REQUIRE("CPU execution mode",wide ? pc>=LONG && pc<long_end : pc>=BOOT && pc<boot_end);
        switch (ins.op) {
        case cli: t->enabled=0; break;
        case sti:
            REQUIRE("interrupt readiness",idt && esp==BASE+11*PAGE);
            t->enabled=1; break;
        case hlt: t->pc=pc; return 1;
        case lgdt: gdt=1; break;
        case read_cr4: eax=cr4; break;
        case write_cr4: cr4=eax; break;
        case write_cr3: cr3=eax; break;
        case rdmsr:
            REQUIRE("EFER read",ecx==EFER);
            eax=efer; edx=0; break;
        case wrmsr:
            REQUIRE("EFER write",ecx==EFER && !edx);
            efer=eax; break;
        case read_cr0: eax=cr0; break;
        case write_cr0:
            REQUIRE("paging prerequisites",cr4==32 && cr3==BASE+PAGE && efer==0x900);
            cr0=eax; break;
        case far64:
            REQUIRE("far jump after PG and WP",gdt && cr0==0x80010001);
            wide=1; next=imm-BASE; break;
        case set_ds: case set_es: case set_ss:
            REQUIRE("data selector",eax==16);
            segments|=1u<<(ins.op-set_ds); break;
        case lidt:
            REQUIRE("IDTR addressing",segments==7 && next+le(pc+3,4)==0x820);
            idt=1; break;
        case inb: case outb:
            REQUIRE("PIO range",edx==ins.port && edx>=UART && edx<UART+8);
            if (ins.op==inb) {
                REQUIRE("UART status register",edx==UART+5);
                ++t->polls;
                eax=(eax & ~255u) | (scenario!=STALLED && t->polls%2==0 ? 32 : 0);
            } else {
                REQUIRE("bounded UART writes",t->count<15);
                t->writes[t->count++]=(edx-UART)*256+(eax & 255);
            }
            break;
        case vga_write16: case vga_read16:
            REQUIRE("volatile MMIO address",edx==VGA);
            if (ins.op==vga_write16) t->vga=(unsigned)le(pc+3,2);
            else eax=(eax & ~65535u) | (t->vga ^ (scenario==FAULT));
            break;
        case plain:
            switch (image[pc]) {
            case 0xb8: eax=imm; break;
            case 0xb9: ecx=imm; break;
            case 0xba: edx=imm; break;
            case 0xbc: esp=imm; break;
            case 0xb0: eax=(eax & ~255u) | imm; break;
            case 0x83: eax|=(unsigned)(int8_t)image[pc+2]; break;
            case 0x81:
                if (image[pc+1]==0xf8) zero=eax==le(pc+2,4);
                else eax|=(unsigned)le(pc+2,4);
                break;
            case 0x66: zero=(eax & 65535)==le(pc+3,2); break;
            case 0xf6: zero=!(eax & image[pc+2]); break;
            case 0xff: zero=!--ecx; break;
            case 0xeb: case 0x75: case 0xe9: case 0x0f:
                if (image[pc]==0xeb || image[pc]==0xe9 || !zero)
                    next+=ins.n==2 ? (unsigned)(int8_t)imm : (unsigned)le(next-4,4);
                break;
            default: failure="unmodeled opcode"; return 0;
            }
            break;
        }
        pc=next;
    }
    failure="no bounded halt";
    return 0;
}

static int execute(void) {
    static const unsigned setup[]={0x303,0x100,0x380,1,0x100,0x303,0x2c7,0x40b};
    Trace t;
    if (!simulate(NORMAL,&t)) return 0;
    REQUIRE("idle with interrupts",t.enabled && le(t.pc,3)==0xfdebf4);
    REQUIRE("UART setup",!memcmp(t.writes,setup,sizeof setup));
    REQUIRE("serial output",t.count==15 && t.polls==14);
    for (unsigned i=0; i<7; ++i) REQUIRE("serial greeting",t.writes[i+8]==(unsigned)"Blade\r\n"[i]);
    REQUIRE("VGA text cell",t.vga==0xf42);
    if (!simulate(BAD_MAGIC,&t)) return 0;
    REQUIRE("invalid boot magic halt",!t.enabled && !t.count && !t.polls && !t.vga && t.pc<LONG);
    if (!simulate(STALLED,&t)) return 0;
    REQUIRE("UART timeout",t.pc==trap+1 && !t.enabled && t.polls==65536 && t.count==8 &&
            !memcmp(t.writes,setup,sizeof setup));
    if (!simulate(FAULT,&t)) return 0;
    REQUIRE("MMIO readback failure",t.pc==trap+1 && !t.enabled);
    return 1;
}

static int mutants(FILE *boot, FILE *text) {
    image[204]^=1;
    REQUIRE("bad MB2 checksum",!headers() && !strcmp(failure,"MB2 checksum"));
    image[204]^=1;
    image[4*PAGE]^=1;
    REQUIRE("extra page",!tables() && !strcmp(failure,"hardware and image ranges"));
    image[4*PAGE]^=1;
    image[5*PAGE]^=2;
    REQUIRE("writable code",!tables() && !strcmp(failure,"exact supervisor W^X"));
    image[5*PAGE]^=2;
    char *last=strrchr(trust,'(');
    if (!last) return 0;
    *last=0;
    REQUIRE("missing axiom",!audit(boot,text) && !strcmp(failure,"effect span and mode"));
    *last='(';
    char *pio=strstr(trust,"pio 0x3fd 0x3fe");
    if (!pio) return 0;
    pio[8]='c';
    REQUIRE("wrong port",!audit(boot,text) && !strcmp(failure,"resource interval"));
    pio[8]='d';
    return audit(boot,text);
}

int main(int argc, char **argv) {
    if (argc!=6) return 2;
    size=read_file(argv[1],image,sizeof image);
    unsigned len=read_file(argv[2],trust,sizeof trust);
    if (!size || !len || memchr(trust,0,len) || !read_file(argv[3],report,sizeof report)) return 1;
    FILE *boot=fopen(argv[4],"r"), *text=fopen(argv[5],"r");
    if (!boot || !text) return 1;
    int ok=headers() && tables() && audit(boot,text) && execute() && mutants(boot,text);
    fclose(boot);
    fclose(text);
    if (!ok) {
        fprintf(stderr,"invariant failed: %s\n",failure ? failure : "input");
        return 1;
    }
    unsigned n=0;
    for (unsigned bits=kinds; bits; bits&=bits-1) ++n;
    printf("kernel_elf_bytes=%u axiom_kinds=%u axiom_sites=%u invariants_passed=%u\n",
           size,n,sites,checks);
    return 0;
}
