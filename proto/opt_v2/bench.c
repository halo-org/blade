#define _POSIX_C_SOURCE 200809L
#include "kernels.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <stdlib.h>
#include <unistd.h>

/* Nine interleaved samples per tier. Each compile sample includes the
 * entire W^X lifecycle. Inputs, validation and resets are not timed. */
enum { SAMPLES = 9, COMPILES = 100, N = 1<<20, SORT_N = 1<<16 };
static Word a[N], b[N], sort_input[SORT_N], gold[SORT_N];
static uint32_t data[N];
static uint8_t bytes[N];
static volatile Word sink;

static Word nanos(void) {
    struct timespec ts;
    int rc = clock_gettime(CLOCK_MONOTONIC,&ts);
    assert(rc == 0);
    return (Word)ts.tv_sec * 1000000000 + ts.tv_nsec;
}
static double median(double *v) {
    for (int i = 1; i < SAMPLES; ++i) {
        double x = v[i];
        int j = i;
        while (j && x < v[j-1]) { v[j] = v[j-1]; --j; }
        v[j] = x;
    }
    return v[SAMPLES/2];
}
// GCC references are one translation unit per function; compile timing
// includes driver, frontend, assembler and object writing, not linking.
#define REF(name) extern Word name(Word,Word,Word)
REF(quicksort); REF(fib); REF(dot); REF(scan); REF(mix);
REF(tail_sum); REF(picker); REF(stride);
Entry const reference[KERNELS] = {quicksort,fib,dot,scan,mix,tail_sum,picker,stride};
int baseline(const Module *, Entry *, void **, size_t *, size_t *, unsigned *);

enum { BASE, LS, TC, SEL, FULL, DEBUG, GCC, MODES };
static const char *const modes[MODES] = {"t25","linear","tail","select_lea","loops","dev","gcc"};

static Image build(const Module *m, int mode) {
    Image img = {0};
    int rc = mode == BASE ? baseline(m,&img.run,&img.mem,&img.capacity,&img.bytes,&img.stats.spills)
        : mode == DEBUG ? compile(m,DEV,&img) : compile_stage(m,RELEASE,mode-LS,&img);
    assert(!rc);
    return img;
}

static double compile_us(const Module *m, int mode) {
    Word start = nanos();
    for (int j = 0; j < COMPILES; ++j) {
        Image img = build(m,mode);
        dispose(&img);
    }
    return (nanos()-start) / (1000.0*COMPILES);
}

static size_t gcc_stats(int k, double *times) {
    char path[] = "/tmp/blade-ref-XXXXXX", cmd[256], line[256], name[80];
    int fd = mkstemp(path);
    assert(fd >= 0 && !close(fd));
    snprintf(cmd,sizeof cmd,"gcc -std=c11 -O3 -DONLY=%d -c reference.c -o %s",k,path);
    for (int i = 0; i < SAMPLES; ++i) {
        Word start = nanos();
        assert(!system(cmd));
        times[i] = (nanos()-start)/1000.0;
    }
    snprintf(cmd,sizeof cmd,"size -A %s",path);
    FILE *pipe = popen(cmd,"r");
    assert(pipe);
    size_t bytes = 0, n;
    while (fgets(line,sizeof line,pipe))
        if (sscanf(line,"%79s %zu",name,&n)==2 && !strncmp(name,".text",5)) bytes += n;
    assert(!pclose(pipe) && !unlink(path) && bytes);
    return bytes;
}

// Count actual register-to-register moves, not the allocator's preferences.
// Disassembly is outside timing; both T25 and v2 use the same decoder.
static unsigned moves(Image img) {
    char path[] = "/tmp/blade-jit-XXXXXX", cmd[256], line[256], op[32], args[128];
    int fd = mkstemp(path);
    assert(fd >= 0 && write(fd,img.mem,img.bytes) == (ssize_t)img.bytes && !close(fd));
    snprintf(cmd,sizeof cmd,"objdump -D -b binary -m i386:x86-64 --no-show-raw-insn %s",path);
    FILE *pipe = popen(cmd,"r");
    assert(pipe);
    unsigned n = 0;
    while (fgets(line,sizeof line,pipe)) {
        if (sscanf(line," %*x: %31s %127s",op,args) != 2) continue;
        assert(strcmp(op,"(bad)"));
        if (!strcmp(op,"mov") && args[0] == '%' && strstr(args,",%") && !strchr(args,'(')) ++n;
    }
    assert(!pclose(pipe) && !unlink(path));
    return n;
}

static double runtime_ms(enum Kernel k, Entry fn, Word expected) {
    static const struct { Word x,y,z; int reps; } runs[] = {
        [QUICKSORT] = {(Word)a,0,SORT_N,1},
        [FIB] = {8*N,0,0,1},
        [DOT] = {(Word)a,(Word)b,N,8},
        [SCAN] = {(Word)bytes,N,255,8},
        [MIX] = {(Word)data,N,0x12345678,3},
        [TAIL_SUM] = {8192,11,7,128},
        [PICKER] = {0,0,0,N},
        [STRIDE] = {8*N,19,20,1},
    };
    if (k == QUICKSORT) memcpy(a,sort_input,sizeof sort_input);
    Word total = 0, start = nanos();
    for (int j = 0; j < runs[k].reps; ++j)
        total += k == PICKER ? fn(a[j],b[j],j) : fn(runs[k].x,runs[k].y,runs[k].z);
    Word elapsed = nanos()-start;
    sink = total;
    if (k == QUICKSORT) assert(!memcmp(a,gold,sizeof gold));
    if (fn != reference[k]) assert(total == expected);
    return elapsed / 1e6;
}

static double compile_sum[MODES], runtime_ratio[MODES], size_ratio[MODES];
static unsigned spill_sum[MODES], move_sum[MODES];

static void summary(int count) {
    puts("kernels,stage,rel_compile_speedup_vs_t25,avg_runtime_ratio_vs_gcc,avg_code_size_ratio_vs_t25,spill_delta,move_delta");
    for (int t = BASE; t <= FULL; ++t) {
        printf("%d,%s,%.6f,%.6f,%.6f,%d,%d\n",count,modes[t],
               compile_sum[BASE]/compile_sum[t],runtime_ratio[t]/count,size_ratio[t]/count,
               (int)spill_sum[t]-(int)spill_sum[BASE],(int)move_sum[t]-(int)move_sum[BASE]);
    }
}

static void pressure(void) {
    Module m;
    pressure_case(&m);
    puts("stress,stage,bytes,spills,reg_moves");
    for (int t = BASE; t <= FULL; ++t) {
        Image img = build(&m,t);
        Word expect = 11-9+2*(9+11);
        for (int j = 1; j <= 40; ++j) expect ^= 9+j;
        assert(img.run(9,11,0) == expect);
        printf("call_pressure,%s,%zu,%u,%u\n",modes[t],img.bytes,img.stats.spills,moves(img));
        dispose(&img);
    }
}

static void run(enum Kernel k) {
    Module m;
    kernel(&m,k);
    Image images[MODES] = {0};
    double c[MODES][SAMPLES], r[MODES][SAMPLES];
    images[GCC].run = reference[k];
    images[GCC].bytes = gcc_stats(k,c[GCC]);
    runtime_ms(k,reference[k],0);
    Word expected = sink;
    for (int t = 0; t < GCC; ++t) {
        images[t] = build(&m,t);
        runtime_ms(k,images[t].run,expected);
    }
    for (int i = 0; i < SAMPLES; ++i) {
        for (int j = 0; j < GCC; ++j) {
            int t = (j+i)%GCC;
            c[t][i] = compile_us(&m,t);
        }
        for (int j = 0; j < MODES; ++j) {
            int t = (j+i)%MODES;
            r[t][i] = runtime_ms(k,images[t].run,expected);
        }
    }
    double gcc_ms = median(r[GCC]);
    for (int t = 0; t < MODES; ++t) {
        Image img = images[t];
        double us = median(c[t]), ms = median(r[t]);
        compile_sum[t] += us;
        runtime_ratio[t] += ms/gcc_ms;
        size_ratio[t] += (double)img.bytes/images[BASE].bytes;
        printf("%s,%s,%.5f,%.6f,%zu",names[k],modes[t],us,ms,img.bytes);
        if (t < GCC) {
            unsigned copies = moves(img);
            move_sum[t] += copies;
            spill_sum[t] += img.stats.spills;
            printf(",%u,%u",img.stats.spills,copies);
            dispose(&img);
        } else printf(",,");
        putchar('\n');
    }
}

int main(void) {
    Word seed = 37;
    for (int i = 0; i < N; ++i) {
        seed ^= seed << 13;
        seed ^= seed >> 7;
        seed ^= seed << 17;
        a[i] = seed;
        b[i] = seed ^ (seed>>15);
        data[i] = seed;
        bytes[i] = seed % 255;
        if (i < SORT_N) sort_input[i] = seed;
    }
    bytes[N-1] = 255;
    memcpy(gold,sort_input,sizeof gold);
    reference[QUICKSORT]((Word)gold,0,SORT_N);
    puts("kernel,stage,compile_us,runtime_ms,bytes,spills,reg_moves");
    for (int k = 0; k < KERNELS; ++k) {
        run(k);
        if (k == MIX) summary(k+1);
    }
    summary(KERNELS);
    pressure();
}
