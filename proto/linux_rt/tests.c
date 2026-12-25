#include "syscall.h"

static unsigned checks;
#define CHECK(x) do { if (!(x)) { \
    static const char msg[] = "FAILED: " #x "\n"; \
    rt_write(2,msg,sizeof msg-1); rt_exit_group(1); \
} ++checks; } while (0)
static int equal(const char *a, const char *b) {
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}
static int failed(Result r, int error) { return r.error == error && r.value == 0; }
static int ok(Result r, long value) { return !r.error && r.value == value; }

static void test_descriptors(const char *path) {
    Byte b[64] = {0};
    RtStat st;
    CHECK(failed(rt_read(-1,b,1),RT_EBADF));
    CHECK(failed(rt_write(-1,b,1),RT_EBADF));
    CHECK(failed(rt_close(-1),RT_EBADF));
    CHECK(failed(rt_fstat(-1,&st),RT_EBADF));
    CHECK(failed(rt_openat(RT_FDCWD,path,RT_RDONLY,0),RT_ENOENT));
    Result open = rt_openat(RT_FDCWD,path,RT_CREAT|RT_EXCL|RT_WRONLY,0600);
    CHECK(!open.error && open.value >= 0);
    int fd = open.value;
    CHECK(failed(rt_read(fd,b,1),RT_EBADF));
    static Byte page[4096];
    CHECK(ok(rt_write(fd,page,sizeof page),sizeof page));
    Byte tiny[3];
    Buffer w = {fd,tiny,sizeof tiny,0,0};
    CHECK(ok(rt_decimal(&w,0),1));
    CHECK(ok(rt_put(&w,"/",1),1));
    CHECK(ok(rt_decimal(&w,~0UL),20));
    CHECK(ok(rt_put(&w,"/",1),1));
    CHECK(ok(rt_hex(&w,~0UL,0),16));
    CHECK(ok(rt_put(&w,"/",1),1));
    CHECK(ok(rt_hex(&w,10,4),4));
    CHECK(failed(rt_hex(&w,0,17),RT_EINVAL));
    CHECK(!rt_flush(&w).error && w.begin == 0 && w.end == 0);
    const char expected[] = "0/18446744073709551615/ffffffffffffffff/000a";
    CHECK(ok(rt_fstat(fd,&st),0) && st.size == (long)(4096+sizeof expected-1));
    CHECK((st.mode & 0777) == 0600);
    CHECK(ok(rt_close(fd),0));
    CHECK(failed(rt_close(fd),RT_EBADF));
    Result partial = rt_put(&w,"abcdef",6);
    CHECK(partial.error == RT_EBADF && partial.value == 3 && w.end == 3 && !w.begin);
    open = rt_openat(RT_FDCWD,path,RT_RDONLY,0);
    CHECK(!open.error);
    fd = open.value;
    CHECK(failed(rt_write(fd,b,1),RT_EBADF));
    Result mapped = rt_mmap(0,sizeof expected-1,RT_PROT_READ,RT_PRIVATE,fd,4096);
    CHECK(!mapped.error && !(mapped.value % 4096));
    const char *mapped_text = (const char *)mapped.value;
    int good = 1;
    for (U64 i = 0; i < sizeof expected-1; ++i) good &= mapped_text[i] == expected[i];
    CHECK(good);
    CHECK(ok(rt_munmap((void *)mapped.value,sizeof expected-1),0));
    CHECK(ok(rt_read(fd,page,sizeof page),sizeof page));
    b[sizeof expected-1] = 0xab;
    CHECK(ok(rt_read(fd,b,sizeof b),sizeof expected-1));
    CHECK(b[sizeof expected-1] == 0xab);
    b[sizeof expected-1] = 0;
    CHECK(equal((char *)b,expected));
    CHECK(ok(rt_read(fd,b,sizeof b),0));
    CHECK(ok(rt_close(fd),0));
}
static void test_memory_and_time(void) {
    int prot = RT_PROT_READ | RT_PROT_WRITE;
    int flags = RT_PRIVATE | RT_ANON;
    CHECK(failed(rt_mmap(0,0,prot,flags,-1,0),RT_EINVAL));
    Result m = rt_mmap(0,4096,prot,flags,-1,0);
    CHECK(!m.error && m.value && !(m.value % 4096));
    volatile Byte *p = (Byte *)m.value;
    CHECK(!p[0] && !p[4095]);
    p[4095] = 0x5a;
    CHECK(p[4095] == 0x5a);
    CHECK(ok(rt_munmap((void *)m.value,4096),0));
    RtTime t;
    CHECK(failed(rt_clock_gettime(-1,&t),RT_EINVAL));
    CHECK(ok(rt_clock_gettime(RT_MONOTONIC,&t),0) && t.nsec >= 0 && t.nsec < 1000000000);
    Byte buf[18] = {0};
    CHECK(failed(rt_getrandom(buf,1,~0u),RT_EINVAL));
    CHECK(ok(rt_getrandom(buf+1,16,0),16) && !buf[0] && !buf[17]);
}

/* Force a partial write followed by EAGAIN. Drain the pipe and resume from
 * the retained suffix. No dependency on a particular pipe capacity. */
static void test_short_write(void) {
    int pipe[2];
    CHECK(ok(syscall6(293,(long)pipe,04000,0,0,0,0),0)); /* pipe2(O_NONBLOCK) */
    Result size = syscall6(72,pipe[1],1032,0,0,0,0);     /* F_GETPIPE_SZ */
    CHECK(!size.error && size.value >= 4096);
    U64 n = size.value;
    Result m = rt_mmap(0,n+1,3,RT_PRIVATE|RT_ANON,-1,0);
    CHECK(!m.error);
    Byte *p = (Byte *)m.value;
    p[n-1] = 42;
    p[n] = 99;
    Buffer w = {pipe[1],p,n+1,0,n+1};
    Result first = rt_flush(&w);
    CHECK(first.error == RT_EAGAIN && first.value == (long)n && w.begin == n);
    CHECK(ok(rt_read(pipe[0],p,n),n) && p[n-1] == 42);
    CHECK(ok(rt_flush(&w),1) && !w.begin && !w.end);
    CHECK(ok(rt_read(pipe[0],p,1),1) && p[0] == 99);
    CHECK(ok(rt_close(pipe[0]),0) && ok(rt_close(pipe[1]),0));
    CHECK(ok(rt_munmap(p,n+1),0));
}

/* Real non-restarting SIGALRM. The handler queues one byte for the retry;
 * the interrupted raw read itself must return EINTR, not the queued byte. */
static volatile int signal_fd, drain;
static void alarm_handler(int signo) {
    Byte b = signo;
    if (drain) {
        Byte page[4096];
        rt_read(signal_fd,page,sizeof page);
    } else rt_write(signal_fd,&b,1);
}
extern void restore(void);
__asm__(".text\n.type restore,@function\nrestore:\nmov $15,%rax\nsyscall\n");
static void arm(void) {
    const long timer[] = {0,0,0,50000}; /* ITIMER_REAL, 50 ms, one-shot */
    CHECK(ok(syscall6(38,0,(long)timer,0,0,0,0),0));
}
static void test_interrupt(void) {
    struct {
        void (*handler)(int);
        U64 flags;
        void (*restorer)(void);
        U64 mask;
    } action = {alarm_handler,0x04000000,restore,0}; /* SA_RESTORER */
    int pipe[2];
    CHECK(ok(syscall6(22,(long)pipe,0,0,0,0,0),0));
    signal_fd = pipe[1];
    CHECK(ok(syscall6(13,14,(long)&action,0,8,0,0),0));
    Byte b[4];
    arm();
    CHECK(failed(rt_read(pipe[0],b,sizeof b),RT_EINTR));
    CHECK(ok(rt_read(pipe[0],b,sizeof b),1) && b[0] == 14);
    Buffer r = {pipe[0],b,sizeof b,0,0};
    arm();
    CHECK(ok(rt_fill(&r),1) && b[0] == 14 && r.end == 1);
    CHECK(ok(rt_fill(&r),1)); /* unconsumed bytes don't block */
    r.begin = r.end;
    /* Reverse the direction: interrupt a write blocked on a full pipe. */
    signal_fd = pipe[0];
    drain = 1;
    Result size = syscall6(72,pipe[1],1032,0,0,0,0);
    CHECK(!size.error && size.value > 0 && size.value % 4096 == 0);
    static Byte zeros[4096];
    for (long n = 0; n < size.value; n += 4096)
        if (!ok(rt_write(pipe[1],zeros,4096),4096)) rt_exit_group(1);
    arm();
    CHECK(failed(rt_write(pipe[1],b,1),RT_EINTR));
    CHECK(ok(rt_write(pipe[1],zeros,4096),4096));
    Buffer w = {pipe[1],b,sizeof b,0,1};
    arm();
    CHECK(ok(rt_flush(&w),1) && !w.end);
    CHECK(ok(rt_close(pipe[1]),0));
    long bytes = 0;
    Result got;
    while ((got = rt_read(pipe[0],zeros,sizeof zeros)).value) bytes += got.value;
    CHECK(!got.error && bytes == size.value-4096+1);
    CHECK(ok(rt_fill(&r),0));
    CHECK(ok(rt_close(pipe[0]),0));
}
int blade_main(long argc, char **argv, char **envp) {
    CHECK(argc == 3 && argv[argc] == 0);
    CHECK(equal(argv[1],"probe") && argv[2][0]);
    CHECK(envp == argv+argc+1 && equal(envp[0],"BLADE=test") && envp[1] == 0);
    test_descriptors(argv[2]);
    test_memory_and_time();
    test_short_write();
    test_interrupt();
    Byte data[32];
    Buffer out = {1,data,sizeof data,0,0};
    rt_decimal(&out,checks);
    rt_put(&out,"\n",1);
    return rt_flush(&out).error != 0;
}
