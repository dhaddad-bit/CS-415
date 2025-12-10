#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "command.h" 
#include "string_parser.h"

extern void set_output_descriptor(int fd);

int main(int argc, char** argv) 
{
    // STEP 1: Determine the mode and set up I/O streams
    FILE *input_stream = stdin;
    FILE *output_stream = stdout;
    int is_interactive_mode = 1; // Assume interactive mode by default
    if (argc == 1) {
        // We are in interactive mode no action needed
        // Input and output streams already correctly set.
    }
    else if ( argc == 3 && strcmp(argv[1], "-f") == 0) {
        // We are in file mode
        is_interactive_mode = 0;
        char* input_file_name = argv[2];

        // Open input file for reading
        input_stream = fopen(argv[2], "r");
        if (input_stream == NULL) {
            perror("Error opening input file");
            return EXIT_FAILURE;
        }
        // Open/create output file for writing
        output_stream = fopen("output.txt", "w");
        if (output_stream == NULL) {
            perror("Error creating output file");
            fclose(input_stream); // Close input file before exiting
            return EXIT_FAILURE;
        }
    }
    else { 
        // Incorrect arguments were provided.
        // Print usage error message and exit.
        fprintf(stderr, "Usage: %s [-f input_file]\n", argv[0]);
        return EXIT_FAILURE;
    }
    set_output_descriptor(fileno(output_stream));
    // TODO: Step 2: The main loop 

    while (1) {
        if (is_interactive_mode) {
            printf(">>> ");
            fflush(stdout); // Not sure if needed? suggested by copilot for errors I was getting
        }
        char* line_buffer = NULL;
        size_t len = 0;
        size_t read_line = getline(&line_buffer, &len, input_stream);
    
        if (read_line == -1 /*return value of getline failure*/) {
            // End of file (file) error reading line (file/interactive) empty line (interactive)
            free(line_buffer); // Memory allocated by getline
            break; // Exit loop
        }
        // STEP 3: Parse and Execute
        int flag = 0; // Flag to indicate if we need to exit the shell
        command_line cmd_line_semi = str_filler(line_buffer, ";"); // Semicolon delimited
        if (cmd_line_semi.num_token == 0) {
            // No commands in line, continue to next iteration
            free_command_line(&cmd_line_semi); // Free empty command line
            free(line_buffer); // Free line buffer after processing all commands
            continue;
        }
        for (int i = 0; i < cmd_line_semi.num_token; i++) {
            command_line cmd_line = str_filler(cmd_line_semi.command_list[i], "\t\n ");  // space/tab/newline delim
            if (cmd_line.num_token == 0) {
                // No commands in segment, next loop iteration
                free_command_line(&cmd_line); // Free empty command line
                continue;
            }
            // Execute each command in command list
            char *cmd = cmd_line.command_list[0];

            if (strcmp(cmd, "exit") == 0) { /* Time to kill process pseudo_shell*/
                flag = 1;
            } else if (strcmp(cmd, "ls") == 0) {
                // Check for correct num arguments (0 for ls)
                if (cmd_line.num_token != 1) {
                    fprintf(output_stream, "Error! Unsupported parameters for command: ls\n");                }
                else {
                    listDir();
                }
            } else if (strcmp(cmd, "pwd") == 0) {
                // Check for correct num args (0 for pwd)
                if (cmd_line.num_token != 1) {
                    fprintf(output_stream, "Error! Unsupported parameters for command: pwd\n");
                }
                else {
                    showCurrentDir();
                }
            } else if (strcmp(cmd, "cd") == 0) {
                // Check for correct num args (1 for cd)
                if (cmd_line.num_token != 2) {
                    fprintf(output_stream, "Error! Unsupported parameters for command: cd\n");
                }
                else {
                    changeDir(cmd_line.command_list[1]);
                }
            } else if (strcmp(cmd, "mkdir") == 0) {
                // Check for correct num args (1 for mkdir)
                if (cmd_line.num_token != 2) {
                    fprintf(output_stream, "Error! Unsupported parameters for command: mkdir\n");
                }
                else {
                    makeDir(cmd_line.command_list[1]);
                }
            } else if (strcmp(cmd, "rm") == 0) {
                // Check for correct num args (1 for rm)
                if (cmd_line.num_token != 2) {
                    fprintf(output_stream, "Error! Unsupported parameters for command: rm\n");
                }
                else {
                    deleteFile(cmd_line.command_list[1]);
                }
            } else if (strcmp(cmd, "cp") == 0) {
                // Check for correct num args
                if (cmd_line.num_token != 3) {
                    fprintf(output_stream, "Error! Unsupported parameters for command: cp\n");
                }
                else {
                    copyFile(cmd_line.command_list[1], cmd_line.command_list[2]);
                }
            } else if (strcmp(cmd, "mv") == 0) {
                // Check for correct num args
                if (cmd_line.num_token != 3) {
                    fprintf(output_stream, "Error! Unsupported parameters for command: mv\n");
                }
                else {
                    moveFile(cmd_line.command_list[1], cmd_line.command_list[2]);
                }
            } else if (strcmp(cmd, "cat") == 0) {
                // Check for correct num args (1 for cat)
                if (cmd_line.num_token != 2) {
                    fprintf(output_stream, "Error! Unsupported parameters for command: cat\n");
                }
                else {
                    displayFile(cmd_line.command_list[1]);
                }
            } else {
                fprintf(output_stream, "Error! Unrecognized command '%s'\n", cmd);
            }
            free_command_line(&cmd_line); // Free space allocated for command line after processing each command

            if (flag) {
                break;
            }
    
        }
        free_command_line(&cmd_line_semi);
        free(line_buffer); 
        if (flag) {
            // EXIT BOTH LOOPS UPON EXIT COMMAND!!!
            break;
        }
    }
    //printf("Exiting pseudo-shell.\n");
    // Step 5: Final Cleanup
    if (input_stream != stdin) {
        fclose(input_stream);
    }
    if (output_stream != stdout) {
        fclose(output_stream);
    }

    return EXIT_SUCCESS;
}