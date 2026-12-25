#define _POSIX_C_SOURCE 200809L
#include "examples.h"
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#define COUNT(a) (sizeof(a)/sizeof(*(a)))
#define FRAGMENT(name, section, local, align, bytes, relocs) \
    {name, section, local, align, sizeof(bytes), bytes, relocs, COUNT(relocs)}

/* Module 1. One direct call, one call through a relocated function pointer,
   then a jump to a module-local exit block. */
static const uint8_t start[] = {
    0xbf,7,0,0,0,          /* mov edi,7 */
    0xe8,0,0,0,0,          /* call increment */
    0xff,0x15,0,0,0,0,     /* call [rip+fn] */
    0xe9,0,0,0,0           /* jmp done */
};
static const Reloc calls[] = {
    {REL32,6,"increment",0}, {RIP32,12,"fn",0}, {REL32,17,"done",0}
};
static const uint8_t done[] = {0x89,0xc7,0xb8,60,0,0,0,0x0f,5};
static const uint8_t unused[] = {0x55,0x48,0x89,0xe5,0xe8,0,0,0,0,0x5d,0xc3};
static const Reloc missing[] = {{REL32,5,"unused_import",0}};
static const Symbol entry[] = {
    FRAGMENT("_start",TEXT,false,16,start,calls),
    {"done",TEXT,true,1,sizeof(done),done,NULL,0},
    FRAGMENT("unreachable",TEXT,true,16,unused,missing)
};

/* Module 2. The only reference to accumulate is the data relocation in
   module 3. The BSS load and store touch the last word of a large buffer. */
static const uint8_t increment[] = {0x03,0x3d,0,0,0,0,0xc3}; /* add edi,[K+4]; ret */
static const Reloc table[] = {{RIP32,2,"K",4}};
static const uint8_t accumulate[] = {
    0x8b,0x05,0,0,0,0,    /* mov eax,[rip+tail]    (initially zero) */
    0x87,0x3d,0,0,0,0,    /* xchg edi,[rip+state]  (24 <-> 18) */
    0x01,0xf8,            /* add eax,edi */
    0x03,0x05,0,0,0,0,    /* add eax,[rip+state] */
    0x89,0x05,0,0,0,0,    /* mov [rip+tail],eax */
    0x8b,0x05,0,0,0,0,    /* mov eax,[rip+tail] */
    0xc3
};
static const Reloc accesses[] = {
    {RIP32,2,"buf",65532}, {RIP32,8,"state",0}, {RIP32,16,"state",0},
    {RIP32,22,"buf",65532}, {RIP32,28,"buf",65532}
};
static const uint8_t dead_loop[] = {0xe9,0,0,0,0};
static const Reloc cycle[] = {{REL32,1,"done",0}};
static const Symbol math[] = {
    FRAGMENT("increment",TEXT,false,4,increment,table),
    FRAGMENT("accumulate",TEXT,false,4,accumulate,accesses),
    FRAGMENT("done",TEXT,true,16,dead_loop,cycle)
};

/* Module 3. The unreferenced constants and BSS should not affect either
   file contents or memory size, including their alignment requirements. */
static const uint8_t k[] = {3,0,0,0, 11,0,0,0, 13,0,0,0, 17,0,0,0};
static const uint8_t state[] = {24,0,0,0}, pointer[8] = {0};
static const Reloc fn[] = {{ABS64,0,"accumulate",0}};
static const uint8_t padding[64] = {0xde,0xad,0xbe,0xef};
static const Symbol tables[] = {
    {"K",RODATA,false,16,sizeof(k),k,NULL,0},
    FRAGMENT("fn",DATA,false,8,pointer,fn),
    {"state",DATA,false,4,sizeof(state),state,NULL,0},
    {"buf",BSS,false,64,65536,NULL,NULL,0},
    {"spare",RODATA,false,4096,sizeof(padding),padding,NULL,0},
    {"scratch",BSS,true,4096,8192,NULL,NULL,0}
};

void example(Module modules[3], bool include_dead) {
    modules[0] = (Module){entry,COUNT(entry) - !include_dead};
    modules[1] = (Module){math,COUNT(math) - !include_dead};
    modules[2] = (Module){tables,COUNT(tables) - 2*!include_dead};
}

void thousand(Module modules[3]) {
    static Symbol symbols[1000];
    static Reloc jumps[1000];
    static char names[1000][24];
    static const uint8_t stop[] = {0xbf,42,0,0,0,0xb8,60,0,0,0,0x0f,5};
    for (int i = 0; i < 1000; ++i) {
        snprintf(names[i],sizeof(names[i]),"block_%03d",i);
        /* Stride 333 visits every symbol and crosses module boundaries. */
        if (i != 667) {
            jumps[i] = (Reloc){REL32,1,names[(i+333)%1000],0};
            symbols[i] = (Symbol){i ? names[i] : "_start",TEXT,false,1,5,dead_loop,jumps+i,1};
        } else symbols[i] = (Symbol){names[i],TEXT,false,1,sizeof(stop),stop,NULL,0};
    }
    modules[0] = (Module){symbols,333};
    modules[1] = (Module){symbols+333,333};
    modules[2] = (Module){symbols+666,334};
}

void run(const char *file, const uint8_t *image, size_t length) {
    FILE *f = fopen(file,"wb");
    if (!f || fwrite(image,1,length,f) != length || fclose(f) || chmod(file,0700)) {
        perror(file); exit(1);
    }
    pid_t pid = fork();
    if (!pid) { execl(file,file,(char *)NULL); _exit(127); }
    int status;
    if (pid < 0 || waitpid(pid,&status,0) < 0) { perror("run"); exit(1); }
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 42) {
        fprintf(stderr,"%s: native execution failed, wait status %d\n",file,status);
        exit(1);
    }
}
