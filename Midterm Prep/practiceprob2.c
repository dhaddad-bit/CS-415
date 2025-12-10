#include <stdio.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <bits/pthreadtypes.h>


int sum = 0;
int array[] = {1, 2, 3, 4};
void* calculate_sum(void* arg) {
    for(int i = 0; i < 4; i++)
    sum += array[i];
    printf("sum = %d\n", sum);
    return NULL;
    }

int main() {
    pthread_t t;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pid_t pid = pthread_create(&t, &attr, calculate_sum, NULL); // blank A: create thread
    pthread_join(t, NULL); // blank B: wait for thread
    return 0;
}
