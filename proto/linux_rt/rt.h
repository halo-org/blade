#ifndef BLADE_LINUX_RT_H
#define BLADE_LINUX_RT_H

/* Linux x86-64 LP64. No libc headers or process-global errno. */
typedef unsigned long U64;
typedef unsigned char Byte;
typedef struct { long value; int error; } Result;
typedef struct { long sec, nsec; } RtTime;
typedef struct {
    U64 dev, ino, nlink;
    unsigned mode, uid, gid, pad;
    U64 rdev;
    long size, block_size, blocks;
    RtTime atime, mtime, ctime;
    long reserved[3];
} RtStat;
_Static_assert(sizeof(U64) == 8 && sizeof(void *) == 8, "Linux x86-64 only");
_Static_assert(sizeof(RtStat) == 144 && __builtin_offsetof(RtStat,size) == 48,
               "kernel fstat layout");

enum {
    RT_ENOENT = 2, RT_EINTR = 4, RT_EIO = 5, RT_EBADF = 9,
    RT_EAGAIN = 11, RT_EINVAL = 22,
    RT_FDCWD = -100, RT_RDONLY = 0, RT_WRONLY = 1, RT_RDWR = 2,
    RT_CREAT = 64, RT_EXCL = 128, RT_TRUNC = 512, RT_CLOEXEC = 02000000,
    RT_PROT_READ = 1, RT_PROT_WRITE = 2, RT_PRIVATE = 2, RT_ANON = 32,
    RT_MONOTONIC = 1
};
int blade_main(long argc, char **argv, char **envp);

/* Contracts model an ordinary kernel with exclusive ownership of descriptors
 * and mappings (no concurrent close, reuse or unmap). FD errors are results,
 * not failed assertions. Partial transfer is success; EINTR is observable. */
/*@ axiomatic Linux {
      predicate opened{L}(integer fd);
      predicate readable{L}(integer fd);
      predicate writable{L}(integer fd);
      predicate region{L}(integer addr, integer len, integer prot);
    }
    predicate result(Result r) = r.error == 0 ||
        (1 <= r.error <= 4095 && r.value == 0);
    predicate transfer(Result r, integer n) = result(r) && 0 <= r.value <= n;
    predicate unit(Result r) = result(r) && r.value == 0;
    predicate ntbs{L}(char *p) = \exists integer k; k >= 0 &&
        \valid_read(p+(0..k)) && \initialized(p+(0..k)) && p[k] == 0;
*/

/*@ requires n == 0 || \valid((Byte *)buf + (0..n-1));
    assigns ((Byte *)buf)[0..n-1];
    ensures transfer(\result,n);
    ensures !opened{Pre}(fd) ==> \result.error == RT_EBADF;
    ensures \result.error == 0 ==> readable{Pre}(fd);
    ensures \result.value > 0 ==>
        \initialized((Byte *)buf + (0..\result.value-1)); */
Result rt_read(int fd, void *buf, U64 n);

/*@ requires n == 0 || (\valid_read((Byte *)buf + (0..n-1)) &&
                        \initialized((Byte *)buf + (0..n-1)));
    assigns \nothing;
    ensures transfer(\result,n);
    ensures !opened{Pre}(fd) ==> \result.error == RT_EBADF;
    ensures \result.error == 0 ==> writable{Pre}(fd); */
Result rt_write(int fd, const void *buf, U64 n);

/*@ requires ntbs((char *)path);
    ensures result(\result);
    ensures \result.error == 0 ==> 0 <= \result.value <= 2147483647 &&
            opened(\result.value) && !opened{Pre}(\result.value);
    ensures path[0] != '/' && dir != RT_FDCWD && !opened{Pre}(dir)
            ==> \result.error != 0; */
Result rt_openat(int dir, const char *path, int flags, unsigned mode);

/*@ ensures unit(\result);
    ensures !opened{Pre}(fd) ==> \result.error == RT_EBADF;
    ensures !opened(fd); */
Result rt_close(int fd);

/*@ requires \valid(out);
    assigns *out;
    ensures unit(\result);
    ensures !opened{Pre}(fd) ==> \result.error == RT_EBADF;
    ensures \result.error == 0 ==> opened{Pre}(fd) && \initialized(out); */
Result rt_fstat(int fd, RtStat *out);

/* Ordinary non-fixed mappings only; offset is in bytes. */
/*@ requires (flags & 16) == 0;
    ensures result(\result);
    ensures \result.error == 0 ==> n > 0 && \result.value % 4096 == 0 &&
        region(\result.value,n,prot) && ((flags & RT_ANON) != 0 || opened{Pre}(fd));
    ensures \result.error == 0 && (flags & RT_ANON) != 0 && (prot & RT_PROT_READ) != 0
        ==> (\forall integer i; 0 <= i < n ==> ((Byte *)\result.value)[i] == 0); */
Result rt_mmap(void *hint, U64 n, int prot, int flags, int fd, U64 offset);

/*@ requires \exists integer prot; region{Pre}((integer)addr,n,prot);
    ensures unit(\result);
    ensures \result.error == 0 ==> (\forall integer prot;
        !region((integer)addr,n,prot)); */
Result rt_munmap(void *addr, U64 n);

/*@ requires \valid(out);
    assigns *out;
    ensures unit(\result);
    ensures \result.error == 0 ==> \initialized(out) && 0 <= out->nsec < 1000000000; */
Result rt_clock_gettime(int clock_id, RtTime *out);

/*@ requires n == 0 || \valid((Byte *)buf + (0..n-1));
    assigns ((Byte *)buf)[0..n-1];
    ensures transfer(\result,n);
    ensures \result.value > 0 ==>
        \initialized((Byte *)buf + (0..\result.value-1)); */
Result rt_getrandom(void *buf, U64 n, unsigned flags);

/*@ requires \true; ensures \false; */
_Noreturn void rt_exit_group(int code);

/* Exclusive, unidirectional stream over caller-owned storage. Maintain
 * 0 <= begin <= end <= cap. rt_fill exposes [begin,end); advance begin
 * to consume. rt_put reports bytes accepted even on a flush error. */
typedef struct {
    int fd;
    Byte *data;
    U64 cap, begin, end;
} Buffer;
Result rt_fill(Buffer *reader);
Result rt_flush(Buffer *writer);
Result rt_put(Buffer *writer, const void *src, U64 n);
Result rt_decimal(Buffer *writer, U64 x);
Result rt_hex(Buffer *writer, U64 x, unsigned min_digits);
#endif
