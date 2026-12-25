#define _POSIX_C_SOURCE 200809L
#include "kernels.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { N = 65536, NODES = 5220, TRIALS = 11, BATCH = 101 };
static Word input[N], copy[N], other[N], queries[N], seed=1234567;
static uint32_t left[N],right[N],tree[NODES*16];
static uint8_t bytes[N];

static Word random64(void) {
    seed ^= seed << 13;
    seed ^= seed >> 7;
    seed ^= seed << 17;
    return seed;
}
static void fill(unsigned node, Word lo, Word hi) {
    if (node>=NODES) return;
    Word step=(hi-lo)/17;
    for (unsigned i=0;i<16;++i) tree[node*16+i]=lo+(i+1)*step;
    for (unsigned i=0;i<17;++i) fill(17*node+i+1,lo+i*step,lo+(i+1)*step);
}
static Word now(void) {
    struct timespec t;
    assert(!clock_gettime(CLOCK_MONOTONIC,&t));
    return t.tv_sec*UINT64_C(1000000000)+t.tv_nsec;
}
static int compare(const void *a,const void *b) {
    Word x=*(const Word *)a,y=*(const Word *)b;
    return (x>y)-(x<y);
}
static double median(Word *samples) {
    qsort(samples,TRIALS,sizeof *samples,compare);
    return (double)samples[TRIALS/2];
}

// Time indirect calls on both sides, exclude initialization and verification.
static Word run(Entry fn, int k, Word *out, Word *duration) {
    Word sum=0, start=now();
    switch (k) {
    case QUICKSORT: sum=fn((Word)out,0,N); break;
    case FIB: sum=fn(4000000,0,0); break;
    case DOT:
        for (int i=0;i<96;++i) sum+=fn((Word)left,(Word)right,N-i%13);
        break;
    case SCAN:
        for (int i=0;i<128;++i) sum+=fn((Word)bytes,N-i%7,255);
        break;
    case MIX:
        for (int i=0;i<16;++i) sum+=fn((Word)left,N,i);
        break;
    case BTREE:
        for (int i=0;i<N;++i) sum+=fn((Word)tree,NODES,queries[i]);
        break;
    }
    *duration=now()-start;
    return sum;
}

int main(void) {
    fill(0,0,UINT64_C(1)<<32);
    for (int i=0;i<N;++i) {
        left[i]=random64(); right[i]=random64(); bytes[i]=random64()%255;
        queries[i]=(uint32_t)random64();
    }
    bytes[N-4]=255;
    double ratios=0,compile_times=0,total_bytes=0;
    puts("kernel,compile_us,elf_bytes,native_ms,gcc_ms,time_ratio,vector_bits");
    for (int k=0;k<=BTREE;++k) {
        Module m;
        kernel(&m,k);
        Image rel;
        assert(!compile(&m,RELEASE,&rel));
        Word build[TRIALS],times[2][TRIALS];
        size_t size=image_size(k,&rel,0);
        for (int t=0;t<TRIALS;++t) {
            Word start=now();
            for (int i=0;i<BATCH;++i) {
                Image img;
                assert(!compile(&m,RELEASE,&img));
                assert(image_size(k,&img,0)==size);
                dispose(&img);
            }
            build[t]=now()-start;
            if (k==QUICKSORT) {
                for (int i=0;i<N;++i) input[i]=random64();
                memcpy(copy,input,sizeof input); memcpy(other,input,sizeof input);
            }
            Word sums[2];
            for (int r=0;r<2;++r) {
                int which=r^(t&1);
                sums[which]=run(which ? reference[k] : rel.run,k,which ? other : copy,&times[which][t]);
            }
            assert(sums[0]==sums[1]);
            if (k==QUICKSORT) assert(!memcmp(copy,other,sizeof copy));
        }
        double us=median(build)/BATCH/1e3, native=median(times[0])/1e6, gcc=median(times[1])/1e6;
        printf("%s,%.6f,%zu,%.6f,%.6f,%.6f,%u\n",names[k],us,size,native,gcc,native/gcc,rel.stats.vector_bits);
        ratios+=native/gcc; compile_times+=us; total_bytes+=size;
        dispose(&rel);
    }
    printf("mean,%.6f,%.6f,,,%.6f,\n",compile_times/6,total_bytes/6,ratios/6);
}
