#include <stdio.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <bits/pthreadtypes.h>
#include <stdlib.h>
#include <string.h>


int counter = 0;
void* add_counter(void* arg) {
    counter = counter + 10;
    return NULL;
}

int main() {
    pthread_t t1, t2, t3;
    pid_t pid = fork(); // line A
    if (pid == 0) {
        pthread_create(&t1, NULL, add_counter, NULL);
        //pthread_join(t1, NULL); //line B
        printf("CHILD: counter = %d\n", counter);
        pthread_create(&t2, NULL, add_counter, NULL);
        // pthread_join(t1, NULL); // line C
        // pthread_join(t2, NULL); // line D
        printf("CHILD: counter = %d\n", counter);
        //_exit(0); // line E
    } else {
        printf("PARENT: counter = %d\n", counter);
        wait(NULL);
        pthread_create(&t3, NULL, add_counter, NULL);
        pthread_join(t3, NULL);
        printf("PARENT: counter = %d\n", counter);
    }
    return 0;
}