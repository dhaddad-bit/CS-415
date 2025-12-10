#include <stdio.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <sys/wait.h>


int array[] = {1, 2, 3, 4};

void calculate_sum(int *sumptr) { // blank A: setup parameter
    int s = 0;
    for(int i = 0; i < 4; i++)
    s += array[i];
    *sumptr = s; // blank B: save results in shared memory
}

int main() {

    // blank C: create shared memory (following line)
    int *sum = mmap(0, sizeof(int), PROT_READ | PROT_WRITE,
    MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    pid_t pid = fork(); // blank D: create child process

    if(pid == 0) { // blank E: distinguish execution paths
        calculate_sum(sum); // blank F: compute
    } else {
        wait(NULL);// blank G: wait for child.
        printf("sum = %d\n",*sum); // blank H: print result
    }
    return 0;
}
