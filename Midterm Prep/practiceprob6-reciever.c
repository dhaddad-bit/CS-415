#include <stdio.h>
#include <stdlib.h>
#include <mqueue.h>
#include <fcntl.h>
#include <sys/stat.h>


#define QUEUE_NAME "/my_mq"
#define MAX_SIZE 4 //sizeof(int)
#define MSG_COUNT 9
int main() {
    // blank A: open message queue
    mqd_t mq = mq_open(QUEUE_NAME, O_RDONLY);
    int buffer; int sum =0;  // blank B: create a buffer
    for (int i = 0; i < MSG_COUNT; i++) {
        ssize_t bytes_read = mq_receive(mq, (char*)&buffer, MAX_SIZE, NULL); // blank C: receive message
        sum += buffer; // blank D: process message
        if (bytes_read > 0) { // blank D: when to print?
            printf("sum = %d\n", sum); // blank D: what to print
        }
    }
    mq_close(mq);
    return 0;
}
