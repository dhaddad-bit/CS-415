/*
 * part4.c 
 * MCP v4.0
 * 
 * Successfully schedules a set of processes
 * 1. Forks all children and immediately SIGSTOP them.
 * 2. Use SIGALARM to implement round-robin
 * 3. SIGALARM handler sends a SIGSTOP to current process and SIGCONT to next process.
 * 4. waitpid(WNOHANG) detects terminated processes and removes them from scheduling list.
 */

#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <errno.h>
#include <signal.h>
#include <sys/signal.h>

// Constants
#define MAX_ARGS 64
#define MAX_LINES 256
#define TIME_QUANTUM 1 // Seconds

//define data structures for the scheduler system
typedef enum 
{
    READY,
    RUNNING,
    SUSPENDED,
    DONE
} ProcessState;

typedef struct 
{
    pid_t pid;
    char* command_line;
    ProcessState state; 
} ProcessControlBlock;

// signal handlers required for part 3 need global variables for PCB array
ProcessControlBlock* pcb_array = NULL;
int num_processes = 0;
volatile int current_running_index = -1;
volatile int processes_finished = 0;


// We need to be able to read a line (coppied from refactored project 1 code)
char** extract_line(char* line) 
{
    char** args = malloc(MAX_ARGS * sizeof(char*));
    if(!args){
        perror("malloc");
        exit(EXIT_FAILURE);
    }

    //initialize variables for parsing (read first line)
    int i=0;
    char* temp = strdup(line);
    if (!temp) {
        perror("strdup");
        free(args);
        exit(EXIT_FAILURE);
    }

    char* token = strtok(temp, " \t\n");
    while (token != NULL && i < MAX_ARGS - 1) { // while file not empty??
        args[i] = strdup(token);
        if (!args[i]) {
            perror("strdup");
            for (int j = 0; j < i; j++) {
                free(args[j]);
            }
            free(args);
            free(temp);
            exit(EXIT_FAILURE);
        }
        i++;
        token = strtok(NULL, " \t\n"); // read line
    }

    args[i] = NULL; // The array should be null terminated for execvp (explained by Google Gemini)
    free(temp);
    return args;
}

// We also need to be able to free the arguments of the args[] array 
// if for some reason the exec function actually fails

void free_args(char** args) {
    if (!args) return;
    for(int i=0; args[i] != NULL; i++) {
        free(args[i]);
    }
    free(args);
}

void cleanup(char** lines, int num_lines, ProcessControlBlock* pcb_array, int num_processes) {
    if (lines) {
        for (int i = 0; i < num_lines; i++) {
            free(lines[i]);   // free(NULL) is safe, so no need to check
            lines[i] = NULL;
        }
    }

    if (pcb_array) {
        for (int i = 0; i < num_processes; i++) {
            free(pcb_array[i].command_line);
            pcb_array[i].command_line = NULL;
        }
        free(pcb_array);
    }
}
// --- PART 4 BIG ADD: read /proc and prints updating status info table --- 
void print_proc_status() {
    // Clear screen / move cursor home // "live update" feature help from AI for this part
    printf("\033[2J\033[H");
    printf("--- MCP v4.0 Process Monitor (PID %d) ---\n\n", getpid());

    // Table Header
    printf("%-10s %-25s %-10s %-10s %-10s %-12s\n",
           "PID", "COMMAND", "STATE", "UTIME(jif)", "STIME(jif)", "VMEM(KB)");
    printf("----------------------------------------------------------------------------------\n");
    
    char proc_path[256];
    char buffer[1024];

    // Loop through managed processes
    for (int i = 0; i < num_processes; i++) {
        const char* state;
        switch(pcb_array[i].state) {
            case READY: state = "READY"; break;
            case RUNNING: state = "RUNNING"; break;
            case SUSPENDED: state = "SUSPENDED"; break;
            case DONE: state = "DONE"; break;
            default: state = "N/A"; break; 
        }
        // Skip process if it is done
        if (pcb_array[i].state == DONE) {
            printf("%-10d %-25.25s %-10s %-10s %-10s %-12s\n", 
                    pcb_array[i].pid, pcb_array[i].command_line, state, "---", "---", "---");
            continue;
        }
        // Build path string to /proc/[pid]/stat
        sprintf(proc_path, "/proc/%d/stat", pcb_array[i].pid);
        FILE* fp = fopen(proc_path, "r");
        if (fp == NULL) {
            // The process may have terminated, get next cycle (caught by waitpid)
            printf("%-10d %-25.25s %-10s %-10s %-10s %-12s\n", 
                    pcb_array[i].pid, pcb_array[i].command_line, state, "N/A", "N/A", "N/A");
            continue;
        }
        // Read single line from /proc/[pid]/stat
        if (fgets(buffer, sizeof(buffer), fp) == NULL) {
            fclose(fp);
            continue;   
        }
        fclose(fp);

        // --- Parse the /proc file line --- 
        char *stats = strrchr(buffer, ')'); // find last parenthesis
        if (!stats) continue;

        char state_char;
        unsigned long ftime = 0, stime = 0, vsize = 0;
        sscanf(stats + 2, "%c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %lu %lu %*d %*d %*d %*d %*d %*d %*u %lu",
               &state_char, &ftime, &stime, &vsize); // Citation: gemini AI parsing help
        // Print out the information formatted
        printf("%-10d %-25.25s %-10s %-10lu %-10lu %-12lu\n",
               pcb_array[i].pid, pcb_array[i].command_line, state, ftime, stime, vsize / 1024);
    }
}
void signal_handler(int signal) 
{
    // --- Part 4 call the new stat function initially --- 
    print_proc_status();
    int status;
    pid_t pid;

    // Check that all terminated children present
    while ((pid = waitpid(-1, &status, WNOHANG)) > 0) {
        for (int i=0; i<num_processes; i++) {
            if (pcb_array[i].pid == pid) {
                if (WIFEXITED(status) || WIFSIGNALED(status)) {
                    if (pcb_array[i].state != DONE) {
                        pcb_array[i].state = DONE;
                        processes_finished++;
                        // printf("MCP: Process %d (%s) terminated.\n", pid, pcb_array[i].command_line);
                    }
                }
                break;
            }
        }
    }
    // if all processes are done: return
    if (processes_finished == num_processes) {
        return;
    }

    // 2. Stop current running process
    if (current_running_index != -1 && pcb_array[current_running_index].state == RUNNING) {
        if (kill(pcb_array[current_running_index].pid, SIGSTOP) < 0) {
            perror("kill (SIGSTOP)");
        }
        pcb_array[current_running_index].state = SUSPENDED;
    }
    // 3. Find The next ready process for RR scheduling (skil DONE as necessary)
    int next_idx = (current_running_index + 1) % num_processes;
    while (pcb_array[next_idx].state == DONE) {
        next_idx = (next_idx + 1) % num_processes;
    }
    current_running_index = next_idx;

    // 4. Continue the next process using SIGCONT
    // printf("MCP: Scheduling process %d (%s)\n", pcb_array[current_running_index].pid, pcb_array[current_running_index].command_line);
    if (kill(pcb_array[current_running_index].pid, SIGCONT) < 0) {
        perror("kill SIGCONT)");
    }
    pcb_array[current_running_index].state = RUNNING;

    // 5. Reset the alarm
    alarm(TIME_QUANTUM);
// Main MVP functionality
}

int main(int argc, char** argv) 
{
    // Parsing execution type from command-line arguments
    // refer to project 1 file mode
    if (argc != 3 || strcmp(argv[1], "-f") != 0) {
        fprintf(stderr, "Invalid use: incorrect number of parameters\n");
        exit(EXIT_FAILURE);
    }
    char *file_name = argv[2];
    char* lines[MAX_LINES] = {0};
    int num_lines = 0;
    char buffer[1024];

    // Read the file
    FILE* fp = fopen(file_name, "r");
    if(fp == NULL) {
        perror("fopen");
        cleanup(lines, num_lines, pcb_array, num_processes);
        exit(EXIT_FAILURE);
    }

    while(num_lines < MAX_LINES && fgets(buffer, sizeof(buffer), fp) != NULL) {
        if (buffer[0] == '\n' || buffer[0] == '#') { // Skip a comment/empty line
            continue;
        }
        // copy over line from buffer into command list
        lines[num_lines] = strdup(buffer);
        if (lines[num_lines] == NULL) {
            perror("strdup");
            exit(EXIT_FAILURE);
        }
        lines[num_lines][strcspn(lines[num_lines], "\n")] = 0; // Remove trailing newline ?? to potentially fix errors (cite gemini)
        num_lines++;
    }
    // Close Open File Pointers;
    fclose(fp);

    // Launch A process for each command in the input file
    // project 2 description psudeo code for launching array of pid processes
    num_processes = num_lines;
    pcb_array = malloc(num_processes * sizeof(ProcessControlBlock));
    if (pcb_array == NULL) {
        perror("malloc");
        cleanup(lines, num_lines, NULL, 0);
        exit(EXIT_FAILURE);
    }

    struct sigaction sa;;
    sa.sa_handler = signal_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;
    if (sigaction(SIGALRM, &sa, NULL) < 0) {
        perror("sigaction");
        exit(EXIT_FAILURE);
    }

    // FORK ALL Chilldren Processes [part3]

    // printf("MCP: Launching %d processes... \n", num_lines);
    for(int i=0; i<num_processes; i++) {
        pcb_array[i].command_line = lines[i]; // Store command line argument
        if (!pcb_array[i].command_line) {
            perror("strdup");
            cleanup(lines, num_lines, pcb_array, num_processes);
            exit(EXIT_FAILURE);
        }
        lines[i] = NULL;
        pcb_array[i].state = READY;

        pid_t pid = fork();

        if (pid < 0) { //invalid -> error:
            perror("fork");
            cleanup(lines, num_lines, pcb_array, num_processes);
            exit(EXIT_FAILURE);
        }

        if(pid == 0) {
            // CHILD PROCESS: should only free local allocations 
            // Unblock SIGALRM before we call exec()
            sigset_t alarm;
            sigemptyset(&alarm);
            sigaddset(&alarm, SIGALRM);
            sigprocmask(SIG_UNBLOCK, &alarm, NULL);

            char ** args = extract_line(pcb_array[i].command_line);
            execvp(args[0], args);
            // Now only seen if execvp fails
            perror("Execvp");
            free_args(args);

            /* free child's inherited copy of the command string so child exits with no reachable heap */
            if (pcb_array) {
                for (int j=0; j<=i; j++) {
                    free(pcb_array[j].command_line); //PLEASE FIX THE MEMLEAK???
                }
                free(pcb_array);
            }

            // free remaining strings still in "lines" array
            for (int j=0; j<num_lines; j++) {
                free(lines[j]);
            }
            _exit(EXIT_FAILURE);
        }

        // Parent Process 
        pcb_array[i].pid = pid;
        // stop immediately after fork
        if (kill(pid, SIGSTOP) < 0) {
            perror("kill (SIGSTOP)");
        }
    }   
    // free(lines); // No longer needed in parent process <= bug?!!! double free??
    // Scheduling for children
    // start the scheduler
    // printf("MCP: Starting scheduler...\n");
    signal_handler(SIGALRM); // triggers first process
    // the main loop waits for all children to finish
    sigset_t empty_set;
    sigemptyset(&empty_set);
    while (processes_finished < num_processes) {
        sigsuspend(&empty_set);
    }
    // printf("MCP: All processes terminated. Exiting.\n");

    // Cleanup
    cleanup(lines, num_lines, pcb_array, num_processes);
    return 0;
}