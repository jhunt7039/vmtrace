#include <iostream>
#include <unistd.h>
#include <sys/ptrace.h>
#include <sys/wait.h>
#include <sys/errno.h>
#include <linux/ptrace.h>
#include <sys/user.h>
#include <string.h>
#include <stdlib.h>
#include <vector>

bool fifo(std::vector<unsigned long long>& pages, unsigned long long page_num, int allocation) {
    for (int i = 0; i < pages.size(); i++) {
        if (pages[i] == page_num) {
            return false;
        }
    }
    if (pages.size() == allocation) {
        pages.erase(pages.begin());
    }
    pages.push_back(page_num);
    return true;
}

bool lru(std::vector<unsigned long long>& pages, unsigned long long page_num, int allocation) {
    for (int i = 0; i < pages.size(); i++) {
        if (pages[i] == page_num) {
            pages.erase(pages.begin() + i);
            pages.push_back(page_num);
            return false;
        }
    }
    if (pages.size() == allocation) {
        pages.erase(pages.begin());
    }
    pages.push_back(page_num);
    return true;
}

bool clock(std::vector<unsigned long long>& pages, std::vector<int>& ref_bits, int& hand, unsigned long long page_num, int allocation) {
    for (int i = 0; i < pages.size(); i++) {
        if (pages[i] == page_num) {
            ref_bits[i] = 1;
            return false;
        }
    }
    if (pages.size() < allocation) {
        pages.push_back(page_num);
        ref_bits.push_back(1);
        return true;
    }
    while (ref_bits[hand] == 1) {
        ref_bits[hand] = 0;
        hand = (hand + 1) % allocation;
    }
    pages[hand] = page_num;
    ref_bits[hand] = 1;
    hand = (hand + 1) % allocation;
    return true;
}

int main(int argc, char* argv[]) {
    const char* policy = "fifo";
    int allocation = 10;
    bool verbose = false;
    bool quiet = false;
    int command_index = -1;
    
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-p") == 0 && i + 1 < argc) {
            policy = argv[i + 1];
            i++;
        }
        else if (strcmp(argv[i], "-n") == 0 && i + 1 < argc) {
            allocation = atoi(argv[i + 1]);
            i++;
        }  
        else if (strcmp(argv[i], "-v") == 0) {
            verbose = true;
        } 
        else if (strcmp(argv[i], "-q") == 0) {
            quiet = true;
        }
        else {
            command_index = i;
            break;
        } 
    }

    if (command_index == -1) {
        printf("No exe provided\n");
        return 1;
    }
    
    if (allocation <= 0) {
        printf("Invalid allocation\n");
        return 1;
    }

    pid_t ch_pid = fork();
    if (ch_pid == 0) {
        // Tell parent to trace this process
        ptrace(static_cast<__ptrace_request>(PTRACE_TRACEME), getpid(), nullptr, nullptr);
        raise(SIGSTOP); // stop myself so the parent can start tracing
        execvp(argv[command_index], &argv[command_index]);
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

	    long page_size = sysconf(_SC_PAGESIZE);
        
        std::vector<unsigned long long> pages;
        std::vector<int> ref_bits;
        int hand = 0;
        unsigned long long ref_count = 0;
        unsigned long long page_faults = 0;
        unsigned long long prev_page = 0;

        while(true) {
            pid_t who = wait(nullptr);
            if (errno)
                perror("After parent wait in loop");
            if (who == -1 || errno) break;
            // Get information about the current system call
            ptrace((__ptrace_request) PTRACE_GETREGS, ch_pid, nullptr, &regs);

	        unsigned long long page_num = regs.rip / page_size;
            ref_count++;

            if (strcmp(policy, "fifo") == 0) {
                if (fifo(pages, page_num, allocation)) {
                    page_faults++;
                }
            }
            else if (strcmp(policy, "lru") == 0) {
                if (lru(pages, page_num, allocation)) {
                    page_faults++;
                }
            }
            else if (strcmp(policy, "clock") == 0) {
                if (clock(pages, ref_bits, hand, page_num, allocation)) {
                    page_faults++;
                }
            }

            if (errno)
                perror("After GET_SYSCALL_INFO");

            if (!quiet) {
                if (page_num != prev_page || ref_count == 1) {
                    printf("[%llu/%llu] At: %llx Page: %llx\n", ref_count, page_faults, regs.rip, page_num);
                }
                else if (verbose == true) {
                    printf("[%llu/%llu] At: %llx\n", ref_count, page_faults, regs.rip);
                }
            }
            prev_page = page_num;

            // Continue tracing to the next system call of the child process
            ptrace((__ptrace_request) PTRACE_SINGLESTEP, ch_pid, nullptr, nullptr);
        }
        double percentage = (double) page_faults / ref_count * 100;
        printf("Page Allocation: %d, RefCount: %llu, Page Faults: %llu (%.4f%%)\n", allocation, ref_count, page_faults, percentage);
    }
    return 0;
}

