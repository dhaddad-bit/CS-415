/*
 * part1.c 
 * MCP v1.0
 * 
 * Reads input file, and launches a new process for each 
 * command in  input file. 
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <errno.h>

// Max args Defined as constant
#define MAX_ARGS 64
// workload file length max defined for buffer overload
#define MAX_LINES 256


// We need to be able to read a line (coppied from refactored project 1 code)
char** extract_line(char* line) 
{
    char ** args = malloc(MAX_ARGS * sizeof(char*));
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
    // 1. Parsing execution type from command-line arguments
    // refer to project 1 file mode
    if (argc != 3 || strcmp(argv[1], "-f") != 0) {
        fprintf(stderr, "Invalid use: incorrect number of parameters\n");
        exit(EXIT_FAILURE);
    }

    char *file_name = argv[2];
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
            for (int j = 0; j < num_lines; j++) {
                free(lines[j]);
            }
            fclose(fp);
            exit(EXIT_FAILURE);
        }
        num_lines++;
    }
    // Close Open File Pointers;
    fclose(fp);

    // 3. Launch A process for each command in the input file
    // project 2 description psudeo code for launching array of pid processes
    pid_t* pids = malloc(num_lines * sizeof(pid_t));
    if (pids == NULL) {
        perror("malloc");
        cleanup(lines, num_lines, NULL);
        exit(EXIT_FAILURE);
    }

    //printf("MCP: Launching %d processes... \n", num_lines);

    for(int i=0; i<num_lines; i++) {
        pids[i] = fork(); // Now returns in two processes, we must track this duplication in powers of 2

        if (pids[i] < 0) { //invalid -> error:
            perror("fork");
            for (int j = 0; j < num_lines; j++) {
                free(lines[j]);
            }
            free(pids);
            exit(EXIT_FAILURE);
        }

        if(pids[i] == 0) {
            // CHILD PROCESS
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

    // Now write for parent process
    // no need for if else, since exec() will only return on error
    // Entering the parent process section of code

    // 4. wait for all child processes to terminate from exec() calls (exec will keep same PID (slides))
    //printf("MCP: Waiting for all processes to terminate...\n");
    int status;
    for (int i = 0; i<num_lines; i++) {
        if (waitpid(pids[i], &status, 0) < 0) {
            perror("waitpid");
        }
    }

    // 5. Cleanup 
    //printf("MCP: All processes terminated. Exiting .\n");
    for (int i = 0; i<num_lines; i++) {
        free(lines[i]);
    }
    free(pids);

    return 0;
}