#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "command.h" 

int main(int argc, char** argv) 
{
    char cmd[128];
    while (1) {
        printf(">>> ");
        scanf("%s", cmd);

        if (strcmp(cmd, "lfcat") == 0) {
            // printf("Restarting loop");
            lfcat();
        }
        else if (strcmp(cmd, "exit") == 0) {
            break; // Exit the loop and terminate shell program
        } else {
            // Unrecognized command handled as in lab2 example pdf
            printf("Error: Unrecognized command!\n"); 
        }
    }
    return 0;
}