// part2.c - Duck Park simulation (multi-threaded, no monitor)
//
// Part 2 requirements implemented:
//   - N passenger threads, C car threads
//   - Each car: load -> run -> unload, repeated
//   - Only ONE car may be LOADING at a time
//   - Multiple cars can RUN concurrently
//   - Cars depart when full OR after W seconds from first boarding
//   - Ride Queue bounded by J; ticket denied if queue length == J
//   - Passengers repeatedly: explore -> ticket -> ride queue -> board -> ride -> unboard
//   - Simulation stops after T seconds (park_open = 0), threads exit cleanly
//
// Build (example):
//   gcc -g -pthread -Wall -o park part2.c
//
// Run (example):
//   ./park -n 10 -c 2 -p 2 -w 1 -r 1 -t 30 -j 3

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <pthread.h>
#include <semaphore.h>
#include <time.h>
#include <stdarg.h>
#include <errno.h>
#include <string.h>

// ---------- Types ----------

typedef enum {
    STATE_EXPLORING,
    STATE_TICKET_QUEUE,
    STATE_RIDE_QUEUE,
    STATE_IN_CAR,
    STATE_RIDING
} PassengerState;

typedef struct Passenger {
    int id;
    pthread_t thread;
    sem_t can_board;
    sem_t can_unboard;
    PassengerState state;
    int rides_taken;
} Passenger;

typedef struct Queue {
    void **buf;
    int cap;
    int front;
    int rear;
    int size;
    pthread_mutex_t mutex;
    pthread_cond_t not_empty;
} Queue;

typedef struct Car {
    int id;
    pthread_t thread;
    int capacity;
    Passenger **seats;
    int num_onboard;
    int trip_seq;
} Car;

// ---------- Global Parameters ----------

int N = 10; // number of passengers
int C = 2;  // number of cars
int P = 2;  // capacity per car
int W = 1;  // car waiting period (seconds)
int R = 1;  // ride duration (seconds)
int T = 30; // park open duration (seconds)
int J = 3;  // ride queue max size

Passenger *passengers = NULL;
Car *cars = NULL;

// Queues
Queue ticket_queue;
Queue ride_queue;

// Locks & condition variables
pthread_mutex_t print_mutex        = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t passenger_state_mu = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t loading_mutex      = PTHREAD_MUTEX_INITIALIZER;  // only one car loads at a time
pthread_mutex_t car_mutex          = PTHREAD_MUTEX_INITIALIZER;  // protects cars[]
pthread_mutex_t seq_mutex          = PTHREAD_MUTEX_INITIALIZER;  // trip sequence assignment
pthread_mutex_t unload_mutex       = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t  unload_cond        = PTHREAD_COND_INITIALIZER;

int global_seq      = 0;  // assigned to car trips
int next_unload_seq = 0;  // ensure FIFO unloading among cars

volatile int park_open = 1;

struct timespec start_ts;

// ---------- Time & Logging ----------

static int current_time_sec(void) {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    long sec = now.tv_sec - start_ts.tv_sec;
    if (sec < 0) sec = 0;
    return (int)sec;
}

static void log_msg(const char *fmt, ...) {
    // Multiple threads call this function, make sure to lock the print_mutex:
    pthread_mutex_lock(&print_mutex);
    printf("[Time: %d] ", current_time_sec());
    // Gemini helped with this next part for vprintf and how to print formatted messages safely with locks.
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    printf("\n");
    fflush(stdout);
    // Unlock the print_mutex: next in line can go (still enforces time order)
    pthread_mutex_unlock(&print_mutex);
}

// ---------- Queue Helpers ----------

static void queue_init(Queue *q, int cap) {
    q->buf   = calloc((size_t)cap, sizeof(void *));
    q->cap   = cap;
    q->front = 0;
    q->rear  = 0;
    q->size  = 0;
    pthread_mutex_init(&q->mutex, NULL);
    pthread_cond_init(&q->not_empty, NULL);
}

static void queue_destroy(Queue *q) {
    free(q->buf);
    pthread_mutex_destroy(&q->mutex);
    pthread_cond_destroy(&q->not_empty);
}

static int enqueue_line(Queue *q, void *item) {
    if (q->size == q->cap) return -1;
    q->buf[q->rear] = item;
    q->rear = (q->rear + 1) % q->cap;
    q->size++;
    pthread_cond_signal(&q->not_empty);
    return 0;
}

static void *dequeue_line(Queue *q) {
    if (q->size == 0) return NULL;
    void *item = q->buf[q->front];
    q->front = (q->front + 1) % q->cap;
    q->size--;
    return item;
}

static int ride_queue_length(void) {
    pthread_mutex_lock(&ride_queue.mutex);
    int len = ride_queue.size;
    pthread_mutex_unlock(&ride_queue.mutex);
    return len;
}

// --------------------------------------
// --- Passenger Lifecycle Functions ---
// --------------------------------------

static void passenger_explore(Passenger *p) {
    pthread_mutex_lock(&passenger_state_mu);
    p->state = STATE_EXPLORING;
    pthread_mutex_unlock(&passenger_state_mu);

    log_msg("Passenger %d entered the park", p->id);
    log_msg("Passenger %d is exploring the park", p->id);

    int explore_time = (rand() % 10) + 1;
    sleep(explore_time);

    if (!park_open) return;

    log_msg("Passenger %d finished exploring, entering the ticket booth", p->id);
}

static int passenger_get_ticket(Passenger *p) {
    // Enter ticket queue
    static pthread_mutex_t booth_mutex = PTHREAD_MUTEX_INITIALIZER;

    pthread_mutex_lock(&ticket_queue.mutex);
    pthread_mutex_lock(&passenger_state_mu);
    p->state = STATE_TICKET_QUEUE;
    pthread_mutex_unlock(&passenger_state_mu);

    log_msg("Passenger %d entering the ticket queue", p->id);
    enqueue_line(&ticket_queue, p);
    pthread_mutex_unlock(&ticket_queue.mutex);

    pthread_mutex_lock(&booth_mutex);

    // Simulate ticket processing time
    sleep(1);

    if (!park_open) {
        pthread_mutex_lock(&ticket_queue.mutex);
        (void)dequeue_line(&ticket_queue);
        pthread_mutex_unlock(&ticket_queue.mutex);
        pthread_mutex_unlock(&booth_mutex);
        return 0; // park closed
    }

    int ride_len = ride_queue_length();
    if (ride_len >= J) {
        // Deny ticket if ride queue is full
        pthread_mutex_lock(&ticket_queue.mutex);
        (void)dequeue_line(&ticket_queue);
        pthread_mutex_unlock(&ticket_queue.mutex);

        log_msg("Passenger %d denied ticket (ride queue full)", p->id);
        pthread_mutex_unlock(&booth_mutex);
        return 0;
    }

    // Grant ticket
    pthread_mutex_lock(&ticket_queue.mutex);
    (void)dequeue_line(&ticket_queue);
    pthread_mutex_unlock(&ticket_queue.mutex);

    log_msg("Passenger %d acquired a ticket", p->id);
    pthread_mutex_unlock(&booth_mutex);
    return 1;
}

static void passenger_enter_ride_queue(Passenger *p) {
    pthread_mutex_lock(&ride_queue.mutex);
    pthread_mutex_lock(&passenger_state_mu);
    p->state = STATE_RIDE_QUEUE;
    pthread_mutex_unlock(&passenger_state_mu);

    log_msg("Passenger %d has entered the ride queue", p->id);
    enqueue_line(&ride_queue, p);
    pthread_mutex_unlock(&ride_queue.mutex);
}

static void passenger_board_car(Passenger *p) {
    pthread_mutex_lock(&passenger_state_mu);
    p->state = STATE_IN_CAR;
    pthread_mutex_unlock(&passenger_state_mu);

    log_msg("Passenger %d is boarding", p->id);
}

static void passenger_unboard_car(Passenger *p) {
    pthread_mutex_lock(&passenger_state_mu);
    p->state = STATE_EXPLORING;
    p->rides_taken++;
    pthread_mutex_unlock(&passenger_state_mu);

    log_msg("Passenger %d unboarded", p->id);
}

// --- Passenger Thread Function ---
static void *passenger_thread(void *arg) {
    Passenger *p = (Passenger *)arg;

    while (park_open) {
        // Explore
        passenger_explore(p);
        if (!park_open) break;

        // Ticket
        if (!passenger_get_ticket(p)) {
            // denied or park closed, just loop again if still open
            continue;
        }
        if (!park_open) break;

        // Ride queue
        passenger_enter_ride_queue(p);

        // Wait until car lets them board
        sem_wait(&p->can_board);
        if (!park_open) break;

        passenger_board_car(p);

        // Wait until car unloads
        sem_wait(&p->can_unboard);

        passenger_unboard_car(p);
    }

    return NULL;
}

// ------------------------------------------
// --- Car Lifecycle Functions ---
// ------------------------------------------

static int car_load(Car *car) {
    pthread_mutex_lock(&loading_mutex);

    pthread_mutex_lock(&car_mutex);
    car->num_onboard = 0;
    pthread_mutex_unlock(&car_mutex);

    log_msg("Car %d invoked load()", car->id);

    int boarded = 0;
    int first_board_time = -1;
    int timedout = 0;

    pthread_mutex_lock(&ride_queue.mutex);

    while (1) {
        if (!park_open && ride_queue.size == 0 && boarded == 0) {
            // park closed, no one waiting, empty car -> done
            pthread_mutex_unlock(&ride_queue.mutex);
            pthread_mutex_unlock(&loading_mutex);
            return 0;
        }

        if (boarded == 0) {
            // Wait indefinitely for the first passenger
            while (ride_queue.size == 0 && park_open) {
                pthread_cond_wait(&ride_queue.not_empty, &ride_queue.mutex);
            }
            if (ride_queue.size == 0 && !park_open) {
                // No first passenger and park closed
                pthread_mutex_unlock(&ride_queue.mutex);
                pthread_mutex_unlock(&loading_mutex);
                return 0;
            }

            Passenger *p = (Passenger *)dequeue_line(&ride_queue);
            if (!p) {
                // should not happen, but be safe
                break;
            }
            car->seats[boarded] = p;
            boarded++;
            car->num_onboard = boarded;

            pthread_mutex_lock(&passenger_state_mu);
            p->state = STATE_IN_CAR;
            pthread_mutex_unlock(&passenger_state_mu);

            sem_post(&p->can_board);
            first_board_time = current_time_sec();
        } else if (boarded < car->capacity) {
            // Wait up to W seconds from first boarding for more passengers
            int elapsed = current_time_sec() - first_board_time;
            if (elapsed >= W) {
                timedout = 1;
                break;
            }

            struct timespec ts;
            clock_gettime(CLOCK_REALTIME, &ts);
            int remaining = W - elapsed;
            if (remaining <= 0) remaining = 1;
            ts.tv_sec += remaining;

            int rc = 0;
            while (ride_queue.size == 0 && park_open && rc == 0) {
                rc = pthread_cond_timedwait(&ride_queue.not_empty,
                                            &ride_queue.mutex, &ts);
            }

            if (ride_queue.size == 0) {
                if (rc == ETIMEDOUT) timedout = 1;
                break;
            }

            Passenger *p = (Passenger *)dequeue_line(&ride_queue);
            if (!p) break;
            car->seats[boarded] = p;
            boarded++;
            car->num_onboard = boarded;

            pthread_mutex_lock(&passenger_state_mu);
            p->state = STATE_IN_CAR;
            pthread_mutex_unlock(&passenger_state_mu);

            sem_post(&p->can_board);
        } else {
            // full
            break;
        }

        if (boarded == car->capacity) break;
    }

    pthread_mutex_unlock(&ride_queue.mutex);
    pthread_mutex_unlock(&loading_mutex);

    if (boarded == 0) {
        // no one boarded (e.g., park closed) -> nothing to do
        return 0;
    }

    if (boarded == car->capacity) {
        log_msg("Car %d is full with %d passengers", car->id, boarded);
    } else if (timedout) {
        log_msg("Car %d waiting period expired", car->id);
    }

    return boarded;
}

static void car_run(Car *car, int boarded) {
    (void)boarded;

    log_msg("Car %d has departed to ride", car->id);

    // Mark passengers as RIDING
    pthread_mutex_lock(&passenger_state_mu);
    for (int i = 0; i < boarded; i++) {
        if (car->seats[i]) {
            car->seats[i]->state = STATE_RIDING;
        }
    }
    pthread_mutex_unlock(&passenger_state_mu);

    sleep(R);

    log_msg("Car %d has returned from the ride", car->id);
}

static void car_unload(Car *car, int boarded) {
    // Assign trip sequence number for FIFO unloading
    pthread_mutex_lock(&seq_mutex);
    car->trip_seq = global_seq++;
    pthread_mutex_unlock(&seq_mutex);

    // Enforce FIFO order among cars
    pthread_mutex_lock(&unload_mutex);
    while (car->trip_seq != next_unload_seq) {
        pthread_cond_wait(&unload_cond, &unload_mutex);
    }

    log_msg("Car %d has invoked unload()", car->id);

    pthread_mutex_unlock(&unload_mutex);

    // Allow passengers to unboard
    for (int i = 0; i < boarded; i++) {
        if (car->seats[i]) {
            sem_post(&car->seats[i]->can_unboard);
            car->seats[i] = NULL;
        }
    }

    pthread_mutex_lock(&car_mutex);
    car->num_onboard = 0;
    pthread_mutex_unlock(&car_mutex);

    // Next car in sequence can unload
    pthread_mutex_lock(&unload_mutex);
    next_unload_seq++;
    pthread_cond_broadcast(&unload_cond);
    pthread_mutex_unlock(&unload_mutex);
}

// --- Car Thread Function ---
static void *car_thread(void *arg) {
    Car *car = (Car *)arg;
    int first_cycle = 1;

    while (1) {
        if (!first_cycle) {
            sleep(1); // small delay between cycles
        }
        first_cycle = 0;

        int boarded = car_load(car);
        if (boarded == 0) {
            if (!park_open) break;
            continue;
        }

        car_run(car, boarded);
        car_unload(car, boarded);

        if (!park_open && ride_queue_length() == 0) {
            // park closed and no one else waiting
            break;
        }
    }

    return NULL;
}

// ---------- Park Timer Thread ----------

static void *park_timer_thread(void *arg) {
    (void)arg;
    sleep((unsigned int)T);

    park_open = 0;

    // Wake cars waiting on ride queue
    pthread_mutex_lock(&ride_queue.mutex);
    pthread_cond_broadcast(&ride_queue.not_empty);
    pthread_mutex_unlock(&ride_queue.mutex);

    return NULL;
}

// ---------- CLI Parsing & Usage ----------

static void usage(const char *prog) {
    fprintf(stderr,
            "USAGE: %s [OPTIONS]\n"
            "OPTIONS:\n"
            "  -n: number of passenger threads\n"
            "  -c: number of car threads\n"
            "  -p: capacity per car\n"
            "  -w: car waiting period\n"
            "  -r: car ride duration\n"
            "  -t: park open duration\n"
            "  -j: Ride Queue max size\n"
            "  -h: display help\n", prog);
}

static void parse_args(int argc, char *argv[]) {
    int opt;
    while ((opt = getopt(argc, argv, "n:c:p:w:r:t:j:h")) != -1) {
        switch (opt) {
            case 'n': N = atoi(optarg); break;
            case 'c': C = atoi(optarg); break;
            case 'p': P = atoi(optarg); break;
            case 'w': W = atoi(optarg); break;
            case 'r': R = atoi(optarg); break;
            case 't': T = atoi(optarg); break;
            case 'j': J = atoi(optarg); break;
            case 'h': usage(argv[0]); exit(0);
            default:  usage(argv[0]); exit(1);
        }
    }
}

// ---------- main ----------

int main(int argc, char *argv[]) {
    parse_args(argc, argv);

    printf("- Number of passenger threads: %d\n", N);
    printf("- Number of cars: %d\n", C);
    printf("- Capacity per car: %d\n", P);
    printf("- Car waiting period: %d\n", W);
    printf("- Car ride duration: %d\n", R);
    printf("- Park duration: %d seconds\n", T);
    printf("- Max ride queue size: %d\n", J);

    clock_gettime(CLOCK_MONOTONIC, &start_ts);
    srand((unsigned int)time(NULL));

    // Init queues
    queue_init(&ticket_queue, N * 2 + 10);
    queue_init(&ride_queue, J);

    // Allocate passengers & cars
    passengers = calloc((size_t)N, sizeof(Passenger));
    cars       = calloc((size_t)C, sizeof(Car));

    for (int i = 0; i < N; i++) {
        passengers[i].id = i;
        sem_init(&passengers[i].can_board,  0, 0);
        sem_init(&passengers[i].can_unboard,0, 0);
        passengers[i].state       = STATE_EXPLORING;
        passengers[i].rides_taken = 0;
    }

    for (int i = 0; i < C; i++) {
        cars[i].id          = i;
        cars[i].capacity    = P;
        cars[i].seats       = calloc((size_t)P, sizeof(Passenger *));
        cars[i].num_onboard = 0;
        cars[i].trip_seq    = 0;
    }

    // Start park timer
    pthread_t timer_thread;
    pthread_create(&timer_thread, NULL, park_timer_thread, NULL);

    // Start car threads
    for (int i = 0; i < C; i++) {
        pthread_create(&cars[i].thread, NULL, car_thread, &cars[i]);
    }

    // Start passenger threads
    for (int i = 0; i < N; i++) {
        pthread_create(&passengers[i].thread, NULL, passenger_thread, &passengers[i]);
    }

    // Join passenger threads
    for (int i = 0; i < N; i++) {
        pthread_join(passengers[i].thread, NULL);
    }

    // Join car threads
    for (int i = 0; i < C; i++) {
        pthread_join(cars[i].thread, NULL);
    }

    // Join timer thread
    pthread_join(timer_thread, NULL);

    // Cleanup
    for (int i = 0; i < N; i++) {
        sem_destroy(&passengers[i].can_board);
        sem_destroy(&passengers[i].can_unboard);
    }

    for (int i = 0; i < C; i++) {
        free(cars[i].seats);
    }

    free(passengers);
    free(cars);

    queue_destroy(&ticket_queue);
    queue_destroy(&ride_queue);

    return 0;
}

// --------------------------------------
// USING THE SAME CODE AS PART 2 : COULDN"T FIGURE OUT HOW TO SIMPLIFY THIS FILE without introducing errors
// --------------------------------------