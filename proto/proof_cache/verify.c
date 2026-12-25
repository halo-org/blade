#define _POSIX_C_SOURCE 200809L
#include "proof.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

static bool parse(const char *s, Digest *d) {
    if (strlen(s) != 64) return false;
    for (int i = 0; i < 64; ++i) {
        char c = s[i];
        int x;
        if ('0' <= c && c <= '9') x = c-'0';
        else if ('a' <= c && c <= 'f') x = c-'a'+10;
        else return false;
        if (!(i%2)) d->bytes[i/2] = x << 4;
        else d->bytes[i/2] |= x;
    }
    return true;
}
static void print(Digest d) {
    for (int i = 0; i < 32; ++i) printf("%02x",d.bytes[i]);
}
static int chunk(void *ctx, uint8_t *dst, size_t n) {
    int fd = *(int *)ctx;
    ssize_t got;
    do got = read(fd,dst,n); while (got < 0 && errno == EINTR);
    return (int)got;
}
static bool load(const char *path, Public *p) {
    int fd = open(path,O_RDONLY);
    if (fd < 0) return false;
    bool ok = get_interface((Source){chunk,&fd},p);
    close(fd);
    return ok;
}

int main(int argc, char **argv) {
    Public self, deps[IMPORTS];
    Job job = {.self=&self};
    if (argc < 5 || argc > 5+IMPORTS || !parse(argv[1],&job.policy) || !parse(argv[2],&job.body)) {
        fputs("usage: bverify MANIFEST_SHA256 BODY_SHA256 file.biface file.bproof|- "
              "[verified-import.biface ...]\n",stderr);
        return 2;
    }
    if (!load(argv[3],&self)) return 1;
    job.n = argc-5;
    for (size_t i = 0; i < job.n; ++i) {
        if (!load(argv[5+i],deps+i)) return 1;
        job.dep[i] = deps+i;
    }
    int fd = !strcmp(argv[4],"-") ? STDIN_FILENO : open(argv[4],O_RDONLY);
    if (fd < 0) return 1;
    Receipt ok;
    bool checked = replay((Source){chunk,&fd},&job,&ok);
    close(fd);
    if (!checked) return 1;
    /* The first field alone is the published dependency key. */
    print(self.id); putchar(' '); print(ok.proof); putchar(' '); print(ok.key); putchar('\n');
    return 0;
}
