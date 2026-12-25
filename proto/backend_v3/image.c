#include "kernels.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

// Explicit, deterministic smoke inputs. The complete writable payload is
// returned by the child so mutations (in particular sorting) are checked.
typedef union { Word words[16]; uint32_t dwords[32]; unsigned char bytes[128]; } Payload;
typedef struct { Word args[3]; unsigned pointers; size_t size; Payload data; } Fixture;

static Fixture example(enum Kernel k) {
    Fixture e = {.size=sizeof(Payload), .pointers=1};
    for (unsigned i=0;i<32;++i) e.data.dwords[i] = 0x1020304u*(37-i);
    switch (k) {
    case QUICKSORT: e.args[2] = 16; break;
    case FIB: e.args[0] = 93; e.size=e.pointers=0; break;
    case SCAN: e.args[1]=128; e.args[2]=e.data.bytes[110]; break;
    case DOT: e.pointers=3; e.args[1]=64; e.args[2]=16; break;
    case MIX: e.args[1]=32; e.args[2]=UINT64_MAX; break;
    case BTREE:
        for (unsigned i=0;i<32;++i) e.data.dwords[i]=i*100;
        e.args[1]=2; e.args[2]=520; break;
    default: assert(0);
    }
    return e;
}

size_t image_size(enum Kernel k, const Image *image, int execute) {
    unsigned char elf[8192];
    Fixture e=example(k);
    size_t size=standalone(image,e.args,e.pointers,&e.data,e.size,elf,sizeof elf);
    assert(size>120 && !memcmp(elf,"\177ELF",4));
    if (!execute) return size;
    assert(!standalone(image,e.args,e.pointers,&e.data,e.size,elf,size-1));
    assert(standalone(image,e.args,e.pointers,&e.data,e.size,elf,sizeof elf)==size);
    char path[128];
    snprintf(path,sizeof path,"build/%s-%d.elf",names[k],execute);
    FILE *fp=fopen(path,"wb");
    assert(fp && fwrite(elf,1,size,fp)==size && !fclose(fp) && !chmod(path,0700));
    for (int i=0;i<3;++i) if ((e.pointers>>i)&1) e.args[i]+=(Word)&e.data;
    Word expected=reference[k](e.args[0],e.args[1],e.args[2]);
    int fds[2];
    assert(!pipe(fds));
    pid_t child=fork();
    assert(child>=0);
    if (!child) {
        close(fds[0]);
        if (dup2(fds[1],STDOUT_FILENO)<0) _exit(126);
        close(fds[1]);
        execl(path,path,(char *)NULL);
        _exit(127);
    }
    close(fds[1]);
    unsigned char reply[sizeof(Word)+sizeof(Payload)+1];
    size_t n=0;
    while (n<sizeof reply) {
        ssize_t r=read(fds[0],reply+n,sizeof reply-n);
        assert(r>=0);
        if (!r) break;
        n+=(size_t)r;
    }
    close(fds[0]);
    int status;
    assert(waitpid(child,&status,0)==child && status==0);
    assert(n==sizeof(Word)+e.size && !memcmp(reply,&expected,sizeof expected));
    assert(!memcmp(reply+sizeof expected,&e.data,e.size));
    return size;
}
