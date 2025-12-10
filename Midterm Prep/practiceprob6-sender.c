#include <stdio.h>
#include <stdlib.h>
#include <mqueue.h>
#include <fcntl.h>
#include <sys/stat.h>


#define QUEUE_NAME "/my_mq"
#define MAX_SIZE 4 //sizeof(int)
#define MSG_COUNT 9
int main() {
    struct mq_attr attr;
    attr.mq_flags = 0; // 0 = blocking mode
    attr.mq_maxmsg = 3; // queue can hold 3 messages
    attr.mq_msgsize = MAX_SIZE;
    attr.mq_curmsgs = 0;

    // blank A: create a message queue
    mqd_t mq = mq_open(QUEUE_NAME, O_CREAT | O_WRONLY, 0666, &attr);

    for (int i = 0; i < MSG_COUNT; i++) {
        int msg = rand() % 100; // random integer message;
        printf("Sending message: %d\n", msg);
        mq_send(mq, (const char*)&msg, sizeof(int), 0); // blank B: send message
        sleep(1);
    }
    mq_close(mq);
    return 0;
}