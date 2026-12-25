#define _POSIX_C_SOURCE 200809L
#include "timer.h"
#include <errno.h>
#include <sys/wait.h>
#include <unistd.h>

/* Wall time for the complete compiler invocation, including static link and strip. */
int main(int argc, char **argv) {
    if (argc < 2) return 1;
    enum { builds = 3 };
    uint64_t samples[builds];
    for (int i = 0; i < builds; ++i) {
        uint64_t start = now_ns();
        pid_t pid = fork();
        if (pid < 0) {
            perror("fork");
            return 1;
        }
        if (pid == 0) {
            execvp(argv[1], argv + 1);
            perror(argv[1]);
            _exit(1);
        }
        int status;
        while (waitpid(pid, &status, 0) < 0) {
            if (errno != EINTR) {
                perror("waitpid");
                return 1;
            }
        }
        if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) return 1;
        samples[i] = now_ns() - start;
    }
    printf("%.6f\n", median_ms(samples, builds));
}
