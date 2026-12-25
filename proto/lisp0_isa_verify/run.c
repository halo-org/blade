#include "extra.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { BASE=0x400000, IMAGE=9190, MIB=1<<20, SIZE=96*MIB,
       STACK=BASE+SIZE-2*MIB, SP=BASE+SIZE-PAGE,
       CONTEXT=0x800000, ACTIVE=CONTEXT+2072, SEMISPACE=16*MIB, VALUES=0x2100000 };
static uint8_t memory[SIZE], pages[SIZE/PAGE];
static X86 x;
static Trace trace;

static void require(int ok, const char *msg) {
    if (!ok) {
        fprintf(stderr,"model fault: %s at rip=%#" PRIx64 "\n",msg,x.cpu.rip);
        exit(125);
    }
}

static size_t read_file(const char *path, void *dst, size_t limit) {
    FILE *f = fopen(path,"rb");
    require(f!=NULL,"open input");
    size_t n = fread(dst,1,limit,f);
    require(fgetc(f)==EOF && !ferror(f) && !fclose(f),"file size");
    return n;
}

static void launch(const char *image) {
    require(x86_init(&x,BASE,SIZE,memory,pages,BASE+3*PAGE),"x86_init");
    require(read_file(image,memory,IMAGE)==IMAGE,"lisp0 size");
    /* test_lisp0.check_elf verifies the single identity-mapped RX PT_LOAD. */
    memset(pages,MAPPED|READ|EXEC,(IMAGE+PAGE-1)/PAGE);
    memcpy(&x.cpu.rip,memory+24,8);
    require(x.cpu.rip==BASE+120,"entry");
    memset(pages+(STACK-BASE)/PAGE,MAPPED|READ|WRITE,2*MIB/PAGE);
    const char *args[] = {"lisp0","case.lisp","quicksort.blade"};
    uint64_t frame[] = {3,0,0,0,0,0,0,0}; /* argc, argv, envp, AT_NULL */
    for (int i=0;i<3;i++) {
        frame[1+i] = SP+128+64*i;
        memcpy(memory+(frame[1+i]-BASE),args[i],strlen(args[i])+1);
        if (i) {
            File *f = &x.os.files[2+i];
            strcpy(f->path,args[i]);
            f->size = read_file(args[i],f->bytes,sizeof f->bytes);
        }
    }
    memcpy(memory+(SP-BASE),frame,sizeof frame);
    x.cpu.gpr[RSP] = SP;
}

static void execute(void) {
    uint64_t steps=0, active=0, low=SP, peak=0;
    unsigned flips=0, calls=0;
    for (;;) {
        require(++steps <= 200000000,"fuel");
        uint64_t off = x.cpu.rip-BASE;
        require(off < IMAGE,"instruction outside lisp0");
        int syscall = memory[off]==0x0f && memory[off+1]==0x05;
        if (syscall) {
            ++calls;
            /* Check the entire requested span, not merely a short transfer
               (or EOF) which could conceal a bad read/write pointer. */
            uint64_t *r = x.cpu.gpr;
            if ((r[RAX]==0 || r[RAX]==1) && r[RDX])
                require(x86_ptr(&x,r[RSI],r[RDX],r[RAX] ? READ : WRITE)!=NULL,"I/O span");
        }
        enum X86Result status = audited_step(&x,&trace);
        if (status==HALT) break;
        if (status!=STEP) {
            fprintf(stderr,"step=%" PRIu64 " status=%d bytes=%02x %02x %02x %02x undefined=%" PRIu64 "\n",
                    steps,status,memory[off],memory[off+1],memory[off+2],memory[off+3],trace.undefined_reads);
            require(0,"bad transition");
        }
        if (syscall) require((int64_t)x.cpu.gpr[RAX]>=0,"unexpected syscall error");
        if (x.cpu.gpr[RSP]<low) low=x.cpu.gpr[RSP];
        /* R13 is Lisp0's next VM value slot, independent of host RSP. */
        uint64_t top = x.cpu.gpr[R13];
        if (top) {
            require(top >= VALUES && top <= VALUES+2*MIB && !(top & 7),"VM stack");
            if (top-VALUES > peak) peak = top-VALUES;
        }
        /* Count completed changes of the collector's active semispace.
           No breakpoint, source edits or guessed GC frequency. */
        if (pages[(CONTEXT-BASE)/PAGE] & READ) {
            uint64_t now;
            memcpy(&now,memory+(ACTIVE-BASE),8);
            if (active && now != active) {
                require(now+SEMISPACE==active || active+SEMISPACE==now,"semispace flip");
                ++flips;
            }
            active = now;
        }
    }
    require(x.os.exited && !trace.undefined_reads && !access_faults && trace.flag_reads,"invalid termination");
    FILE *stats = fopen("stats","w");
    require(stats!=NULL,"stats");
    fprintf(stats,"%" PRIu64 " %u %u %" PRIu64 " %" PRIu64 " %" PRIu64,
            steps,flips,calls,trace.flag_reads,trace.strings,SP-low);
    fprintf(stats," %" PRIu64 " %" PRIu64 " %" PRIu64,peak,trace.undefined_reads,access_faults);
    for (int i=0;i<FORMS;i++) fprintf(stats," %" PRIu64,trace.forms[i]);
    require(!fclose(stats),"stats close");
}

int main(int argc, char **argv) {
    require(argc==2,"expected path to lisp0");
    launch(argv[1]);
    execute();
    for (int i=1;i<=2;i++) {
        File *f = &x.os.files[i];
        require(fwrite(f->bytes,1,f->size,i==1 ? stdout : stderr)==f->size,"output");
    }
    return x.os.status;
}
