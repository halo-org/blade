#define _GNU_SOURCE
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static uint64_t ns(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC,&t)) abort();
    return (uint64_t)t.tv_sec*1000000000+t.tv_nsec;
}
static void launch(void) {
    char *argv[]={"./startup.elf","A",NULL}, *env[]={"B=1",NULL};
    pid_t child=vfork();
    if (child<0) abort();
    if (!child) { execve(argv[0],argv,env); _exit(255); }
    int status;
    if (waitpid(child,&status,0)!=child || !WIFEXITED(status) || WEXITSTATUS(status)!=2+'A'+'B') abort();
}
int main(void) {
    enum { RUNS=1001 };
    uint64_t samples[RUNS];
    for (int i=0;i<20;i++) launch();
    for (unsigned i=0;i<RUNS;i++) {
        uint64_t before=ns();
        launch();
        uint64_t duration=ns()-before;
        unsigned j=i;
        while (j && samples[j-1]>duration) { samples[j]=samples[j-1]; --j; }
        samples[j]=duration;
    }
    printf("startup_us=%.3f p90_us=%.3f runs=%d (vfork+execve+exit_group+waitpid)\n",
           samples[RUNS/2]/1000.,samples[9*RUNS/10]/1000.,RUNS);
}
