#define _POSIX_C_SOURCE 200809L
#include "fixtures.h"
#include "traces.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static Arena scratch;
static Replay replay;
static uint64_t ns(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC,&t)) abort();
    return (uint64_t)t.tv_sec*1000000000+t.tv_nsec;
}
static size_t batch(void) {
    size_t steps=0;
    for (size_t i=0; i<COUNT(examples); ++i) {
        const Fixture *f=&examples[i];
        size_t n=check_goal(f->goal,f->proof,f->size,&scratch);
        if (!n) abort();
        steps+=n;
    }
    return steps;
}
static size_t wide(void) {
    size_t steps=0;
    for (size_t i=0; i<COUNT(traces); ++i) {
        const Trace *t=&traces[i];
        size_t n=refute(t->vc,t->data,t->n,&replay);
        if (!n) abort();
        steps+=n;
    }
    return steps;
}
static void time_it(const char *prefix, const char *metric, size_t (*func)(void), int repeat) {
    size_t steps=func()*repeat;
    uint64_t times[21];
    for (size_t i=0; i<COUNT(times); ++i) {
        size_t n=0;
        uint64_t t=ns();
        for (int j=0; j<repeat; ++j) n+=func();
        t=ns()-t;
        if (!t || n!=steps) abort();
        size_t j=i;
        while (j && t<times[j-1]) { times[j]=times[j-1]; --j; }
        times[j]=t;
    }
    printf("%s%s_per_sec=%.0f %s%s=%zu %s%s_median_ns=%llu\n",
           prefix,metric,1e9*steps/times[COUNT(times)/2],prefix,metric,steps,
           prefix,metric,(unsigned long long)times[COUNT(times)/2]);
}
int main(int argc, char **argv) {
    const char *prefix=argc>1 ? argv[1] : "";
    printf("stack_arena_bytes=%zu wide_arena_bytes=%zu\n",sizeof scratch,sizeof replay);
    time_it(prefix,"check_steps",batch,2000);
    time_it(prefix,"trace_records",wide,8000);
}
