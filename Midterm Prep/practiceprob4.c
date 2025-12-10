#include <stdio.h>
#include <unistd.h>
#include <pthread.h>


void* print_message(void* arg) {

    printf("Hello from thread!");
    return NULL;
    }
int main() {
fork();
fork(); // line A
printf("Hello from process!");
pthread_t t1;
pthread_create(&t1, NULL, print_message, NULL);//line B
pthread_join(t1, NULL); // line C
printf("Main process finished\n");
return 0;
}
