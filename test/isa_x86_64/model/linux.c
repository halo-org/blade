#include "x86.h"

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/mman.h>

int x86_init(X86 *x, uint64_t base, size_t size, uint8_t *memory,
             uint8_t *permissions, uint64_t heap)
{
    if (!size || (base | size | heap) % PAGE || base + size < base ||
        heap < base || heap > base + size)
        return 0;
    memset(x, 0, sizeof *x);
    x->base = base;
    x->size = size;
    x->memory = memory;
    x->permissions = permissions;
    memset(permissions, 0, size / PAGE);
    x->cpu.rip = base;
    x->cpu.rflags = 0x202;
    x->cpu.mxcsr = 0x1f80;
    x->defined = STATUS;
    x->os.heap = x->os.brk = heap;
    for (int i = 0; i < 3; ++i) {
        x->os.fds[i].file = &x->os.files[i];
        x->os.fds[i].flags = i ? O_WRONLY : O_RDONLY;
    }
    return 1;
}

void *x86_ptr(X86 *x, uint64_t address, size_t bytes, unsigned access)
{
    uint64_t off = address - x->base;
    if (!bytes || off >= x->size || bytes > x->size - off)
        return NULL;
    for (size_t p = off / PAGE; p <= (off + bytes - 1) / PAGE; ++p)
        if ((x->permissions[p] & access) != access)
            return NULL;
    if (x->allow && !x->allow(address, bytes, access)) return NULL;
    return x->memory + off;
}

/* Paths are in a single flat namespace rooted at the current directory. */
static int open_at(X86 *x, int dir, uint64_t ptr, unsigned flags)
{
    char path[PATH_SIZE];
    for (unsigned i = 0; ; ++i) {
        if (i == sizeof path) return -ENAMETOOLONG;
        char *p = x86_ptr(x, ptr + i, 1, READ);
        if (!p) return -EFAULT;
        if (!(path[i] = *p)) break;
    }
    if (!path[0]) return -ENOENT;
    if (path[0] != '/' && dir != AT_FDCWD) return -EBADF;
    if (flags & ~(O_ACCMODE | O_CREAT | O_TRUNC | O_APPEND | O_EXCL | O_CLOEXEC))
        return -EINVAL;
    unsigned fd = 0;
    while (fd < FDS && x->os.fds[fd].file) ++fd;
    if (fd == FDS) return -EMFILE;
    unsigned i = 3;
    while (i < FILES && x->os.files[i].path[0] && strcmp(path, x->os.files[i].path)) ++i;
    if (i == FILES) return flags & O_CREAT ? -ENOSPC : -ENOENT;
    File *f = &x->os.files[i];
    if (!f->path[0]) {
        if (!(flags & O_CREAT)) return -ENOENT;
        strcpy(f->path, path);
    } else if ((flags & O_CREAT) && (flags & O_EXCL)) return -EEXIST;
    if (flags & O_TRUNC) f->size = 0;
    x->os.fds[fd] = (Fd){ f, 0, flags };
    return fd;
}

static int transfer(X86 *x, int writing, unsigned fd, uint64_t address, uint64_t count)
{
    if (fd >= FDS) return -EBADF;
    Fd *d = &x->os.fds[fd];
    File *f = d->file;
    if (!f || (d->flags & O_ACCMODE) == (writing ? O_RDONLY : O_WRONLY))
        return -EBADF;
    if (!count) return 0;
    unsigned pos = writing && (d->flags & O_APPEND) ? f->size : d->offset;
    unsigned limit = writing ? CAPACITY : f->size;
    if (pos >= limit) return writing ? -ENOSPC : 0;
    if (count > limit - pos) count = limit - pos;
    unsigned n = 0;
    while (n < count) {
        uint8_t *p = x86_ptr(x, address + n, 1, writing ? READ : WRITE);
        if (!p) {
            if (!n) return -EFAULT;
            break;
        }
        if (writing) f->bytes[pos + n] = *p;
        else *p = f->bytes[pos + n];
        ++n;
    }
    if (writing && f->size < pos + n) {
        if (pos > f->size) memset(f->bytes + f->size, 0, pos - f->size);
        f->size = pos + n;
    }
    d->offset = pos + n;
    return n;
}

static uint64_t align_up(uint64_t a)
{
    return (a + PAGE - 1) & -(uint64_t)PAGE;
}

static int vacant(X86 *x, uint64_t a, uint64_t n)
{
    uint64_t off = a - x->base;
    if (n > x->size || off > x->size - n) return 0;
    for (size_t p = 0; p < n / PAGE; ++p)
        if (x->permissions[off / PAGE + p]) return 0;
    return 1;
}

static void map(X86 *x, uint64_t a, size_t n, unsigned prot)
{
    memset(x->permissions + (a - x->base) / PAGE, prot | MAPPED, n / PAGE);
    memset(x->memory + (a - x->base), 0, n);
}

static uint64_t map_private(X86 *x, uint64_t a, uint64_t len, unsigned prot,
                            unsigned flags, unsigned fd, uint64_t offset)
{
    if (!len || offset % PAGE || prot > 7 || !(flags & MAP_PRIVATE) ||
        (flags & ~(MAP_PRIVATE | MAP_FIXED | MAP_ANONYMOUS))) return -EINVAL;
    File *f = NULL;
    if (!(flags & MAP_ANONYMOUS)) {
        if (fd >= FDS || !x->os.fds[fd].file) return -EBADF;
        if ((x->os.fds[fd].flags & O_ACCMODE) == O_WRONLY) return -EACCES;
        f = x->os.fds[fd].file;
        /* No demand paging or SIGBUS on file pages strictly beyond EOF. */
        if (offset >= f->size || len > align_up(f->size) - offset) return -EINVAL;
    }
    if (len > x->size) return -ENOMEM;
    size_t n = align_up(len);
    if (flags & MAP_FIXED) {
        if (a % PAGE) return -EINVAL;
        if (a - x->base > x->size - n) return -ENOMEM;
    } else {
        a -= a % PAGE;
        if (!a || !vacant(x, a, n)) {
            a = x->base + x->size - n;
            while (!vacant(x, a, n)) {
                if (a == x->base) return -ENOMEM;
                a -= PAGE;
            }
        }
    }
    map(x, a, n, prot);
    if (f) {
        size_t bytes = f->size - offset;
        memcpy(x->memory + (a - x->base), f->bytes + offset, bytes < n ? bytes : n);
    }
    return a;
}

static uint64_t set_brk(X86 *x, uint64_t a)
{
    if (a >= x->os.heap && a <= x->base + x->size) {
        uint64_t old = align_up(x->os.brk), end = align_up(a);
        if (old < end) {
            if (!vacant(x, old, end - old)) return x->os.brk;
            map(x, old, end - old, READ | WRITE);
        } else if (old > end) {
            memset(x->permissions + (end - x->base) / PAGE, 0, (old - end) / PAGE);
        }
        x->os.brk = a;
    }
    return x->os.brk;
}

enum X86Result x86_syscall(X86 *x)
{
    uint64_t *r = x->cpu.gpr, a = r[RDI], b = r[RSI], c = r[RDX];
    r[RCX] = x->cpu.rip;
    r[R11] = x->cpu.rflags;
    switch (r[RAX]) {
    case 0: case 1: r[RAX] = transfer(x, r[RAX], a, b, c); break;
    case 3:
        if ((unsigned)a >= FDS || !x->os.fds[(unsigned)a].file) r[RAX] = -EBADF;
        else { x->os.fds[(unsigned)a].file = NULL; r[RAX] = 0; }
        break;
    case 9: r[RAX] = map_private(x, a, b, c, r[R10], r[R8], r[R9]); break;
    case 11:
        if (a % PAGE || !b || b > x->size || a - x->base > x->size - b)
            r[RAX] = -EINVAL;
        else {
            memset(x->permissions + (a - x->base) / PAGE, 0, align_up(b) / PAGE);
            r[RAX] = 0;
        }
        break;
    case 12: r[RAX] = set_brk(x, a); break;
    case 60: case 231:
        x->os.status = a;
        x->os.exited = 1;
        return HALT;
    case 257: r[RAX] = open_at(x, a, b, c); break;
    default: r[RAX] = -ENOSYS;
    }
    return STEP;
}
