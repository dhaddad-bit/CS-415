/*
 * part2.c 
 * MCP v2.0
 * 
 * Controlling children using signals (like factorio)
 * 1. Children wait for SIGUR1 before they execute (exec)
 * 2. Parents starts children with SIGUR1
 * 3. Parent stops children with SIGSTOP
 * 4. Parent continues children with SIGCONT
 * 5. Parent will wait for termination of all children before continuing.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <errno.h>
#include <sys/signal.h>
#include <signal.h>

// Constants
#define MAX_ARGS 64
#define MAX_LINES 256

// We need to be able to read a line (coppied from refactored project 1 code)
char** extract_line(char* line) 
{
    char ** args = malloc(MAX_ARGS * sizeof(char*));
    // STILL GETTING MEM LEAKS!
    if(!args){
        perror("malloc");
        exit(EXIT_FAILURE);
    }

    //initialize variables for parsing (read first line)
    int i=0;
    char* temp = strdup(line);
    // STILL GETTING MEM LEAKS!
    if (!temp) {
        perror("strdup");
        free(args);
        exit(EXIT_FAILURE);
    }

    char* token = strtok(temp, " \t\n");
    while (token != NULL && i < MAX_ARGS - 1) { // while file not empty??
        args[i] = strdup(token);
        // STILL GETTING MEM LEAKS!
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

void cleanup(char** lines, int num_lines, pid_t *pids) {
    if(lines) {
        for (int i=0; i < num_lines; i++) {
            free(lines[i]);
        }
    }
    if (pids) free(pids);
}
// Main MVP functionality

int main(int argc, char** argv) 
{
    // Parsing execution type from command-line arguments
    // refer to project 1 file mode
    if (argc != 3 || strcmp(argv[1], "-f") != 0) {
        fprintf(stderr, "Invalid use: incorrect number of parameters\n");
        exit(EXIT_FAILURE);
    }
    char *file_name = argv[2];

    // Read the file
    FILE* fp = fopen(file_name, "r");
    if(fp == NULL) {
        perror("fopen");
        exit(EXIT_FAILURE);
    }

    char* lines[MAX_LINES];
    int num_lines = 0;
    char buffer[1024];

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
        num_lines++;
    }
    // Close Open File Pointers;
    fclose(fp);

    // Launch A process for each command in the input file
    // project 2 description psudeo code for launching array of pid processes
    pid_t* pids = malloc(num_lines * sizeof(pid_t));
    if (pids == NULL) {
        perror("malloc");
        exit(EXIT_FAILURE);
    }

    // 1.  SIGNAL Setup
    sigset_t sigset;
    sigemptyset(&sigset);
    sigaddset(&sigset, SIGUSR1); // Wait for this signal

    // 1. BLock the signal in parent. Children then inherit this code by default of fork
    if (sigprocmask(SIG_BLOCK, &sigset, NULL) < 0) {
        perror("sigpromask");
        exit(EXIT_FAILURE);
    }

    // printf("MCP: Launching %d processes... \n", num_lines);

    for(int i=0; i<num_lines; i++) {
        pids[i] = fork(); // Now returns in two processes, we must track this duplication in powers of 2

        if (pids[i] < 0) { //invalid -> error:
            perror("fork");
            exit(EXIT_FAILURE);
        }

        if(pids[i] == 0) {
            // CHILD PROCESS
            // before doing anything WAIT for SIGUSR1
            // ("PID %d: Waiting for SIGUSR1...\n", getpid());
            int sig;
            if (sigwait(&sigset, &sig) != 0) { // sigwait will wait (don't use while loop (this is obvious now))
                perror("sigwait");
                exit(EXIT_FAILURE);
            }
            // printf("PID %d: Received SIGUSR1, executing...\n", getpid());

            //procede with original exec call
            char** args = extract_line(lines[i]);
            execvp(args[0], args);

            // exec function retuns means error on switch to new process. bad things
            perror("Execvp"); // Given an invalid program name
            free_args(args);
            // Free memory before child process terminates/exits
            for (int j = 0; j < num_lines; j++) { // lines were allocated individually
                free(lines[j]);
            }
            free(pids);
            exit(EXIT_FAILURE);
        }
    }
    // --- CODE FOR PARENT PROCESS 
    // 2. Send the SIGUSR1 to start up children trains
    // printf("MCP: Sending SIGUSR1 to all children...\n");
    for(int i=0; i<num_lines; i++) {
        if(kill(pids[i], SIGUSR1) < 0) {
            perror("kill (SIGUSR1)");
        }
    }
    // 3. Send SIGSTOP to suppend the children
    // printf("MCP: Sending SIGSTOP to all children...\n");
    for (int i=0; i<num_lines; i++) {
        if (kill(pids[i], SIGSTOP) <0) {
            perror("kill (SIGSTOP)");
        }
    }
    // 4. Send SIGCONT to resume the children processes
    // printf("MCP: Sending SIGCONT to all children...\n");
    for(int i=0; i<num_lines; i++){
        if(kill(pids[i], SIGCONT) <0) {
            perror("kill (SIGCONT)");
        }
    }

    // Now write for parent process
    // no need for if else, since exec() will only return on error
    // Entering the parent process section of code

    // 5. wait for all child processes to terminate from exec() calls (exec will keep same PID (slides))
    // printf("MCP: Waiting for all processes to terminate...\n");
    int status;
    for (int i = 0; i<num_lines; i++) {
        if (waitpid(pids[i], &status, 0) < 0) {
            perror("waitpid");
        }
    }

    // 5. Cleanup 
    // printf("MCP: All processes terminated. Exiting .\n");
    for (int i = 0; i<num_lines; i++) {
        free(lines[i]);
    }
    free(pids);

    return 0;
}