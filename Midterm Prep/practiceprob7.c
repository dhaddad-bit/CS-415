#include <stdio.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>



int main() {
    int *counter = mmap(0, sizeof(int), PROT_READ | PROT_WRITE,
                                        MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    *counter = 0;
    if (fork() == 0) {
        for (int i = 0; i < 10; i++)
            (*counter)++;

    } else {
        // wait(NULL) // line A
        for (int i = 0; i < 10; i++)
            (*counter)++;

        wait(NULL); // line B
        printf("Final counter = %d\n", *counter);
    }
}