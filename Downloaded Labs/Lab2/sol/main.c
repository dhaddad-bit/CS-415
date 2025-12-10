#include <stdio.h>
#include <string.h>
#include "command.h"

int main(){
    char cmd[128];
    while(1){
        printf(">>> ");
        scanf("%s", cmd);

        if (strcmp(cmd, "lfcat") == 0) {
            // printf("Restarting the process.\n");
            lfcat();
        } 
        else if (strcmp(cmd, "exit") == 0){
            // printf("Unknown command.\n");
            break;
        }
        else{
            printf("Error. Unrecognized command.\n");
        }
    }

    return 0;
}