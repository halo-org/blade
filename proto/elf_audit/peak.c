/* Independent lower-bound witness. Single-step only the child running
   the test seed built from this checkout. An empty offset in asm0
   hits the deepest error path before any frame unwinds. */
#include <fcntl.h>
#include <stdio.h>
#include <sys/ptrace.h>
#include <sys/user.h>
#include <sys/wait.h>
#include <unistd.h>

int main(int argc, char **argv) {
    int in[2];
    if (argc != 2 || pipe(in)) return 1;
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
    if (write(in[1],input,sizeof input) != sizeof input) return 1;
    close(in[1]);
    unsigned long long peak = 0, sp = 0;
    for (unsigned i = 0; i < 20000; ++i) {
        int status;
        if (waitpid(pid,&status,0) != pid) return 1;
        if (WIFEXITED(status) && WEXITSTATUS(status) == 1 && peak) {
            printf("%llu\n",peak);
            return 0;
        }
        if (!WIFSTOPPED(status)) return 1;
        struct user_regs_struct r;
        if (ptrace(PTRACE_GETREGS,pid,0,&r) < 0) return 1;
        if (!i) sp = r.rsp;
        if (sp-r.rsp > peak) peak = sp-r.rsp;
        if (ptrace(PTRACE_SINGLESTEP,pid,0,0) < 0) return 1;
    }
    return 1;
}
