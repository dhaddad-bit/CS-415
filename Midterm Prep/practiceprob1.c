#include <stdio.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>


int sum = 0;
int array[] = {1, 2, 3, 4};

void calculate_sum() {
    for (int i = 0; i < 4; i++) {
        sum += array[i];
    }    
    printf("sum = %d\n", sum);
}

int main() {
    pid_t pid = fork(); //create child process
    if (pid == 0) { //blank B: distinguish execution paths
        calculate_sum(); //blank C: compute

    } else {
        wait(NULL); // blank D: wait for child process to finish
    }
    return 0;
}


