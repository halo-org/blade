#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include "elf64.h"

uint32_t hello(XCode *), fib(XCode *), dot_sse2(XCode *), dot_avx2(XCode *);
static void check(const char *name, uint32_t (*gen)(XCode *), const char *expected, int status) {
    uint8_t buf[1024];
    memset(buf, 0xa5, sizeof buf);
    XFix fix[16];
    XCode c = x_elf_begin(buf, sizeof buf, fix, 16);
    uint32_t n = gen(&c);
    if (!n || c.error) { fprintf(stderr, "%s: encode error %d\n", name, c.error); exit(1); }
    FILE *f = fopen(name, "wb");
    if (!f || fwrite(buf, 1, n, f) != n || fclose(f) || chmod(name, 0700)) {
        perror(name); exit(1);
    }
    int fd[2], result = 0;
    if (pipe(fd)) { perror("pipe"); exit(1); }
    pid_t pid = fork();
    if (pid < 0) { perror("fork"); exit(1); }
    if (!pid) {
        close(fd[0]);
        if (dup2(fd[1], 1) < 0) _exit(126);
        close(fd[1]);
        alarm(2);
        execl(name, name, (char *)0);
        _exit(127);
    }
    close(fd[1]);
    char actual[128];
    size_t len = 0;
    while (len < sizeof actual) {
        ssize_t k = read(fd[0], actual + len, sizeof actual - len);
        if (k < 0) { perror("read"); exit(1); }
        if (!k) break;
        len += k;
    }
    close(fd[0]);
    if (waitpid(pid, &result, 0) != pid || !WIFEXITED(result) || WEXITSTATUS(result) != status ||
        len != strlen(expected) || memcmp(actual, expected, len)) {
        fprintf(stderr, "%s: stdout size %zu, wait status %d\n", name, len, result); exit(1);
    }
    printf("%s: %u bytes, stdout verified (%zu bytes), exit %d\n", name, n, len, status);
}
int main(void) {
    check("hello.elf", hello, "Hello, world!\n", 0);
    check("fib.elf", fib, "", 55);
    int expected = 0;
    for (int i = 1; i <= 8; ++i) expected += i * (9 - i);
    check("dot-sse2.elf", dot_sse2, "", expected);
    check("dot-avx2.elf", dot_avx2, "", expected);
}
