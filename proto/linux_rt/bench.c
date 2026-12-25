#include "hist.h"

static U64 now_ns(void) {
    RtTime t;
    if (rt_clock_gettime(RT_MONOTONIC,&t).error) rt_exit_group(1);
    return t.sec * 1000000000UL + t.nsec;
}
int blade_main(long argc, char **argv, char **envp) {
    (void)envp;
    if (argc != 2) return 2;
    enum { CHUNKS = 1024, RUNS = 8 };
    static Byte data[65536];
    U64 size = sizeof data * CHUNKS;
    Result fd = rt_openat(RT_FDCWD,argv[1],RT_WRONLY|RT_CREAT|RT_EXCL,0600);
    if (fd.error) return 1;
    for (U64 i = 0; i < sizeof data; ++i) data[i] = (Byte)i;
    Buffer w = {fd.value,data,sizeof data,0,0};
    for (int i = 0; i < CHUNKS; ++i) {
        w.end = sizeof data;
        if (rt_flush(&w).error) return 1;
    }
    if (rt_close(w.fd).error) return 1;

    /* Time only the buffered read + histogram on a warm regular file. */
    U64 ns = 0;
    for (int i = 0; i < RUNS; ++i) {
        fd = rt_openat(RT_FDCWD,argv[1],RT_RDONLY,0);
        if (fd.error) return 1;
        Buffer in = {fd.value,data,sizeof data,0,0};
        U64 counts[256];
        U64 start = now_ns();
        Result got = histogram(&in,counts);
        ns += now_ns() - start;
        if (got.error || (U64)got.value != size || rt_close(in.fd).error) return 1;
        for (unsigned j = 0; j < 256; ++j)
            if (counts[j] != size/256) return 1;
    }
    if (!ns) return 1;
    Buffer out = {1,data,sizeof data,0,0};
    rt_put(&out,"bytes=",6);
    rt_decimal(&out,RUNS*size);
    rt_put(&out," ns=",4);
    rt_decimal(&out,ns);
    rt_put(&out," io_mb_s=",9);
    rt_decimal(&out,RUNS*size*1000/ns);
    rt_put(&out,"\n",1);
    return rt_flush(&out).error != 0;
}
