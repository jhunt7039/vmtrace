#include <iostream>
#include <unistd.h>
#include <sys/ptrace.h>
#include <sys/wait.h>
#include <sys/errno.h>
#include <linux/ptrace.h>
#include <sys/user.h>

int main(int argc, char* argv[]) {
    pid_t ch_pid = fork();
    if (ch_pid == 0) {
        // Tell parent to trace this process
        ptrace(static_cast<__ptrace_request>(PTRACE_TRACEME), getpid(), nullptr, nullptr);
        raise(SIGSTOP); // stop myself so the parent can start tracing
        char *args[] = {(char *) "ls", (char *) "-l", nullptr};
        execvp(args[0], args);
    } else {
        user_regs_struct regs;
        // Wait for the child to stop before starting to trace its system calls
        wait(nullptr);
        perror("After first wait in parent");
        ptrace((__ptrace_request) PTRACE_SETOPTIONS, ch_pid, nullptr, PTRACE_O_TRACESYSGOOD);
        perror("After PTRACE_SETOPTIONS");
        // Start tracing at the (first) system call of the child process
        ptrace((__ptrace_request) PTRACE_SINGLESTEP, ch_pid, nullptr, nullptr);
        perror("After PTRACE_SYSCALL");
        while(true) {
            pid_t who = wait(nullptr);
            if (errno)
                perror("After parent wait in loop");
            if (who == -1 || errno) break;
            // Get information about the current system call
            ptrace((__ptrace_request) PTRACE_GETREGS, ch_pid, null_ptr, &regs);
            if (errno)
                perror("After GET_SYSCALL_INFO");
            printf("%llx\n", regs.rip);
            // Continue tracing to the next system call of the child process
            ptrace((__ptrace_request) PTRACE_SINGLESTEP, ch_pid, nullptr, nullptr);
        }
        std::cout << "From Parent" << std::endl;
    }
    return 0;
}

