/* Independent lower-bound witness for the test fixtures and trusted seeds
   built from this checkout. The asm0 input reaches its deepest error path.
   An exit status alone cannot witness stack peaks larger than 255 bytes. */
#include <fcntl.h>
#include <stdio.h>
#include <signal.h>
#include <sys/ptrace.h>
#include <sys/user.h>
#include <sys/wait.h>
#include <unistd.h>

int main(int argc, char **argv) {
    int in[2];
    if ((argc != 2 && argc != 3) || pipe(in)) return 1;
    pid_t pid = fork();
    if (pid < 0) return 1;
    if (!pid) {
        close(in[1]);
        if (dup2(in[0],0) < 0 || dup2(open("/dev/null",O_WRONLY),1) < 0 ||
            ptrace(PTRACE_TRACEME,0,0,0) < 0) _exit(2);
        execl(argv[1],argv[1],(char *)0);
        _exit(2);
    }
    close(in[0]);
    const char input[] = "mov rax [rbx+]";
    if (argc == 3 && write(in[1],input,sizeof input) != sizeof input) return 1;
    close(in[1]);
    unsigned long long peak = 0, sp = 0;
    for (unsigned i = 0; i < 20000; ++i) {
        int status;
        if (waitpid(pid,&status,0) != pid) return 1;
        if (WIFEXITED(status) && peak) {
            if (argc == 3 && WEXITSTATUS(status) != 1) return 1;
            printf("%llu\n",peak);
            return 0;
        }
        if (!WIFSTOPPED(status) || WSTOPSIG(status) != SIGTRAP) return 1;
        struct user_regs_struct r;
        if (ptrace(PTRACE_GETREGS,pid,0,&r) < 0) return 1;
        if (!i) sp = r.rsp;
        if (r.rsp > sp) return 1;
        if (sp-r.rsp > peak) peak = sp-r.rsp;
        if (ptrace(PTRACE_SINGLESTEP,pid,0,0) < 0) return 1;
    }
    return 1;
}
