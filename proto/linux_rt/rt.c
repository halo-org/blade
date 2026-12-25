#include "syscall.h"

Result rt_read(int fd, void *buf, U64 n) {
    return syscall6(0,fd,(long)buf,n,0,0,0);
}
Result rt_write(int fd, const void *buf, U64 n) {
    return syscall6(1,fd,(long)buf,n,0,0,0);
}
Result rt_openat(int dir, const char *path, int flags, unsigned mode) {
    return syscall6(257,dir,(long)path,flags,mode,0,0);
}
Result rt_close(int fd) {
    return syscall6(3,fd,0,0,0,0,0);
}
Result rt_fstat(int fd, RtStat *out) {
    return syscall6(5,fd,(long)out,0,0,0,0);
}
Result rt_mmap(void *hint, U64 n, int prot, int flags, int fd, U64 offset) {
    return syscall6(9,(long)hint,n,prot,flags,fd,offset);
}
Result rt_munmap(void *addr, U64 n) {
    return syscall6(11,(long)addr,n,0,0,0,0);
}
Result rt_clock_gettime(int clock_id, RtTime *out) {
    return syscall6(228,clock_id,(long)out,0,0,0,0);
}
Result rt_getrandom(void *buf, U64 n, unsigned flags) {
    return syscall6(318,(long)buf,n,flags,0,0,0);
}
_Noreturn void rt_exit_group(int code) {
    for (;;) syscall6(231,code,0,0,0,0,0);
}

/* Compilers may lower aggregate initialization to memset even freestanding. */
void *memset(void *dst, int byte, U64 n) {
    void *start = dst;
    __asm__ volatile("rep stosb" : "+D"(dst), "+c"(n) : "a"((Byte)byte) : "memory");
    return start;
}
