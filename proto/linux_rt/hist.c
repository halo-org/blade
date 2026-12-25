#include "hist.h"

static int fail(const char *op, int error) {
    Byte msg[64];
    Buffer err = {2, msg, sizeof msg, 0, 0};
    U64 n = 0;
    while (op[n]) ++n;
    rt_put(&err,op,n);
    rt_put(&err,": errno=",8);
    rt_decimal(&err,error);
    rt_put(&err,"\n",1);
    rt_flush(&err);
    return 1;
}
static int emit(const U64 counts[256]) {
    Byte storage[4096];
    Buffer out = {1, storage, sizeof storage, 0, 0};
    for (unsigned i = 0; i < 256; ++i) {
        Result r = rt_hex(&out,i,2);
        if (!r.error) r = rt_put(&out," ",1);
        if (!r.error) r = rt_decimal(&out,counts[i]);
        if (!r.error) r = rt_put(&out,"\n",1);
        if (r.error) return r.error;
    }
    return rt_flush(&out).error;
}
int blade_main(long argc, char **argv, char **envp) {
    (void)envp;
    if (argc > 2) {
        static const char usage[] = "usage: hist [FILE]\n";
        rt_write(2,usage,sizeof usage-1);
        return 2;
    }
    static Byte storage[65536];
    Buffer in = {0, storage, sizeof storage, 0, 0};
    if (argc == 2) {
        Result opened;
        do opened = rt_openat(RT_FDCWD,argv[1],RT_RDONLY|RT_CLOEXEC,0);
        while (opened.error == RT_EINTR);
        if (opened.error) return fail("openat",opened.error);
        in.fd = opened.value;
    }
    U64 counts[256];
    Result read = histogram(&in,counts);
    /* On Linux close releases the descriptor even on EINTR; never retry. */
    int closed = argc == 2 ? rt_close(in.fd).error : 0;
    if (read.error) return fail("read",read.error);
    if (closed) return fail("close",closed);
    int error = emit(counts);
    return error ? fail("write",error) : 0;
}
