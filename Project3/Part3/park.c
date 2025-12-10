// =========================
//  Duck Park - Part 3
//  CS 415, Fall 2025
//  Multi-car, multi-passenger simulation + monitor *process*
//  Uses Pthreads for simulation and mmap + shared pthread_mutex
//  for IPC and non-interleaved printing.
// =========================

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/time.h>
#include <errno.h>
#include <time.h>
#include <string.h>
#include <stdarg.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <sys/wait.h>

#define MAX_CARS 32

// --------------------------
// Monitor / IPC State
// --------------------------

typedef enum {
    CAR_WAITING = 0,
    CAR_LOADING,
    CAR_RUNNING,
    CAR_UNLOADING
} CarState;

typedef struct {
    // queue / passenger summaries
    int ticket_q_len;
    int ride_q_len;
    int passengers_exploring;
    int park_open;          // 1=open, 0=closing/closed

    // car info
    int num_cars;
    int car_state[MAX_CARS];
    int car_onboard[MAX_CARS];

    // shared time base (seconds)
    long start_sec;

    // print lock shared across *processes*
    pthread_mutex_t print_lock;
} MonitorState;

// pointer to shared monitor region
static MonitorState *g_mon = NULL;

// local fallback print lock (only used very early if g_mon==NULL)
static pthread_mutex_t local_print_lock = PTHREAD_MUTEX_INITIALIZER;

// --------------------------
// Park Structure
// --------------------------

typedef struct {

    // Config
    int num_passengers;
    int num_cars;
    int cap_per_car;
    int car_wait_time;
    int ride_dur;
    int park_open_dur;
    int max_ride_queue;

    // Global flag
    int park_is_open;

    // Synchronization
    pthread_mutex_t lock;
    pthread_cond_t ticket_booth_cond;
    pthread_cond_t ride_queue_cond;
    pthread_cond_t car_loading_cond;
    pthread_cond_t car_unloading_cond;

    // Queues / counts
    int passengers_in_ticket_queue;
    int passengers_in_ride_queue;
    int passengers_exploring;

    // Loading state
    int loading_car_id;            // -1 if none loading
    int passengers_on_loading_car; // currently boarding on loading car

    // Unloading order
    int cur_unloading_car;         // which car ID may unload next
    int passengers_unboarded;      // count for the current unloading car

    // Car state (simulation side)
    int car_state[MAX_CARS];       // CarState
    int car_onboard[MAX_CARS];     // passengers onboard for current trip

} Park;

static Park DuckPark;

// --------------------------
// Time helper
// --------------------------

long get_cur_time() {
    struct timeval tv;
    gettimeofday(&tv, NULL);

    // If monitor shared region has a time base, use that so
    // parent + child processes share the same timeline.
    if (g_mon && g_mon->start_sec != 0) {
        return tv.tv_sec - g_mon->start_sec;
    }

    // Fallback: process-local start
    static long local_start = 0;
    if (local_start == 0) local_start = tv.tv_sec;
    return tv.tv_sec - local_start;
}

// --------------------------
// Print wrapper
// --------------------------

static void log_msg(const char *fmt, ...) {
    va_list ap;

    if (g_mon) {
        pthread_mutex_lock(&g_mon->print_lock);
    } else {
        pthread_mutex_lock(&local_print_lock);
    }

    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    fflush(stdout);

    if (g_mon) {
        pthread_mutex_unlock(&g_mon->print_lock);
    } else {
        pthread_mutex_unlock(&local_print_lock);
    }
}



// --------------------------
// Usage
// --------------------------

void print_usage() {
    printf("USAGE: ./park [OPTIONS]\n");
    printf("  -n  passengers\n");
    printf("  -c  cars\n");
    printf("  -p  capacity per car\n");
    printf("  -w  wait time (seconds)\n");
    printf("  -r  ride duration (seconds)\n");
    printf("  -t  park open duration (seconds)\n");
    printf("  -j  max ride queue size\n");
    printf("  -h  display this help\n");
}

// --------------------------
// Init defaults
// --------------------------

void init_park_defaults() {
    DuckPark.num_passengers = 10;
    DuckPark.num_cars       = 2;
    DuckPark.cap_per_car    = 2;
    DuckPark.car_wait_time  = 1;
    DuckPark.ride_dur       = 1;
    DuckPark.park_open_dur  = 30;
    DuckPark.max_ride_queue = 3;
}

// --------------------------
// Init monitor shared state
// --------------------------

void init_monitor_shared() {
    g_mon = mmap(NULL, sizeof(MonitorState),
                 PROT_READ | PROT_WRITE,
                 MAP_SHARED | MAP_ANONYMOUS,
                 -1, 0);
    if (g_mon == MAP_FAILED) {
        perror("mmap");
        exit(1);
    }
    memset(g_mon, 0, sizeof(MonitorState));

    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_setpshared(&attr, PTHREAD_PROCESS_SHARED);
    pthread_mutex_init(&g_mon->print_lock, &attr);
    pthread_mutexattr_destroy(&attr);

    // mark park open by default; num_cars set in init_park()
    g_mon->park_open = 1;
}

// --------------------------
// Init park (threads side)
// --------------------------

void init_park() {
    pthread_mutex_init(&DuckPark.lock, NULL);
    pthread_cond_init(&DuckPark.ticket_booth_cond, NULL);
    pthread_cond_init(&DuckPark.ride_queue_cond, NULL);
    pthread_cond_init(&DuckPark.car_loading_cond, NULL);
    pthread_cond_init(&DuckPark.car_unloading_cond, NULL);

    DuckPark.park_is_open = 1;

    DuckPark.passengers_in_ticket_queue = 0;
    DuckPark.passengers_in_ride_queue   = 0;
    DuckPark.passengers_exploring       = 0;

    DuckPark.loading_car_id            = -1;
    DuckPark.passengers_on_loading_car = 0;

    DuckPark.cur_unloading_car   = 0;
    DuckPark.passengers_unboarded = 0;

    if (DuckPark.num_cars > MAX_CARS)
        DuckPark.num_cars = MAX_CARS;

    for (int i = 0; i < DuckPark.num_cars; i++) {
        DuckPark.car_state[i]   = CAR_WAITING;
        DuckPark.car_onboard[i] = 0;
    }

    if (g_mon) {
        g_mon->num_cars = DuckPark.num_cars;
        g_mon->ticket_q_len = 0;
        g_mon->ride_q_len   = 0;
        g_mon->passengers_exploring = 0;
        for (int i = 0; i < DuckPark.num_cars; i++) {
            g_mon->car_state[i]   = CAR_WAITING;
            g_mon->car_onboard[i] = 0;
        }
    }
}

// -----------------------------
// Passenger lifecycle
// -----------------------------

void passenger_explore(int id) {
    log_msg("[Time: %ld] Passenger %d is exploring the park\n",
           get_cur_time(), id);

    int sleep_time = (rand() % 10) + 1;
    sleep(sleep_time);

    log_msg("[Time: %ld] Passenger %d finished exploring, entering the ticket booth\n",
           get_cur_time(), id);
}

void passenger_get_ticket(int id) {
    pthread_mutex_lock(&DuckPark.lock);

    DuckPark.passengers_exploring--;
    if (g_mon) g_mon->passengers_exploring = DuckPark.passengers_exploring;

    log_msg("[Time: %ld] Passenger %d entering the ticket queue\n",
           get_cur_time(), id);

    DuckPark.passengers_in_ticket_queue++;
    if (g_mon) g_mon->ticket_q_len = DuckPark.passengers_in_ticket_queue;

    while (DuckPark.passengers_in_ride_queue >= DuckPark.max_ride_queue &&
           DuckPark.park_is_open) {
        pthread_cond_wait(&DuckPark.ticket_booth_cond, &DuckPark.lock);
    }

    if (!DuckPark.park_is_open) {
        DuckPark.passengers_in_ticket_queue--;
        if (g_mon) g_mon->ticket_q_len = DuckPark.passengers_in_ticket_queue;
        pthread_mutex_unlock(&DuckPark.lock);
        return;
    }

    DuckPark.passengers_in_ticket_queue--;
    if (g_mon) g_mon->ticket_q_len = DuckPark.passengers_in_ticket_queue;

    log_msg("[Time: %ld] Passenger %d acquired a ticket\n",
           get_cur_time(), id);

    pthread_mutex_unlock(&DuckPark.lock);
}

void passenger_enter_ride_queue(int id) {
    pthread_mutex_lock(&DuckPark.lock);

    log_msg("[Time: %ld] Passenger %d has entered the ride queue\n",
           get_cur_time(), id);

    DuckPark.passengers_in_ride_queue++;
    if (g_mon) g_mon->ride_q_len = DuckPark.passengers_in_ride_queue;

    // let cars know someone is waiting
    pthread_cond_broadcast(&DuckPark.car_loading_cond);
    pthread_mutex_unlock(&DuckPark.lock);
}

// returns car id boarded, or -1 if park closed
int passenger_board_car(int id) {
    pthread_mutex_lock(&DuckPark.lock);

    while (DuckPark.park_is_open) {
        if (DuckPark.loading_car_id != -1 &&
            DuckPark.passengers_on_loading_car < DuckPark.cap_per_car &&
            DuckPark.passengers_in_ride_queue > 0) {

            int car_id = DuckPark.loading_car_id;

            DuckPark.passengers_in_ride_queue--;
            if (g_mon) g_mon->ride_q_len = DuckPark.passengers_in_ride_queue;

            DuckPark.passengers_on_loading_car++;
            DuckPark.car_onboard[car_id] = DuckPark.passengers_on_loading_car;
            if (g_mon) g_mon->car_onboard[car_id] = DuckPark.car_onboard[car_id];

            log_msg("[Time: %ld] Passenger %d is boarding car %d\n",
                   get_cur_time(), id, car_id);

            // notify car that a passenger boarded
            pthread_cond_broadcast(&DuckPark.car_loading_cond);

            pthread_mutex_unlock(&DuckPark.lock);
            return car_id;
        }

        pthread_cond_wait(&DuckPark.ride_queue_cond, &DuckPark.lock);
    }

    pthread_mutex_unlock(&DuckPark.lock);
    return -1;
}

void passenger_unboard_car(int id, int car_id) {
    pthread_mutex_lock(&DuckPark.lock);

    while (DuckPark.park_is_open ||
           DuckPark.car_state[car_id] == CAR_UNLOADING) {

        if (DuckPark.car_state[car_id] == CAR_UNLOADING &&
            DuckPark.cur_unloading_car == car_id) {

            log_msg("[Time: %ld] Passenger %d unboarded (from car %d)\n",
                   get_cur_time(), id, car_id);

            DuckPark.passengers_unboarded++;

            // wake car to check if all passengers are out
            pthread_cond_broadcast(&DuckPark.car_unloading_cond);
            pthread_mutex_unlock(&DuckPark.lock);

            // re-enter park and explore again
            pthread_mutex_lock(&DuckPark.lock);
            DuckPark.passengers_exploring++;
            if (g_mon) g_mon->passengers_exploring = DuckPark.passengers_exploring;
            pthread_mutex_unlock(&DuckPark.lock);

            return;
        }

        pthread_cond_wait(&DuckPark.car_unloading_cond, &DuckPark.lock);
    }

    pthread_mutex_unlock(&DuckPark.lock);
}

// -----------------------------
// Passenger thread
// -----------------------------

void *passenger_thread(void *arg) {
    int id = *((int *)arg);
    free(arg);

    log_msg("[Time: %ld] Passenger %d entered the park\n",
           get_cur_time(), id);

    pthread_mutex_lock(&DuckPark.lock);
    DuckPark.passengers_exploring++;
    if (g_mon) g_mon->passengers_exploring = DuckPark.passengers_exploring;
    pthread_mutex_unlock(&DuckPark.lock);

    while (DuckPark.park_is_open) {

        passenger_explore(id);
        if (!DuckPark.park_is_open) break;

        passenger_get_ticket(id);
        if (!DuckPark.park_is_open) break;

        passenger_enter_ride_queue(id);

        int my_car = passenger_board_car(id);
        if (my_car == -1) break;

        passenger_unboard_car(id, my_car);
    }

    return NULL;
}

// -----------------------------
// Car logic
// -----------------------------

int car_load(int car_id) {
    pthread_mutex_lock(&DuckPark.lock);

    while (DuckPark.loading_car_id != -1 && DuckPark.park_is_open)
        pthread_cond_wait(&DuckPark.car_loading_cond, &DuckPark.lock);

    if (!DuckPark.park_is_open) {
        pthread_mutex_unlock(&DuckPark.lock);
        return 0;
    }

    DuckPark.loading_car_id = car_id;
    DuckPark.passengers_on_loading_car = 0;
    DuckPark.car_state[car_id] = CAR_LOADING;
    if (g_mon) g_mon->car_state[car_id] = CAR_LOADING;

    log_msg("[Time: %ld] Car %d invoked load()\n",
           get_cur_time(), car_id);

    // wake passengers in ride queue
    pthread_cond_broadcast(&DuckPark.ride_queue_cond);

    while (DuckPark.park_is_open) {

        // full: depart
        if (DuckPark.passengers_on_loading_car >= DuckPark.cap_per_car)
            break;

        // no one yet and no one in queue: wait indefinitely
        if (DuckPark.passengers_on_loading_car == 0 &&
            DuckPark.passengers_in_ride_queue == 0) {
            pthread_cond_wait(&DuckPark.car_loading_cond, &DuckPark.lock);
            continue;
        }

        // at least one onboard: wait up to W seconds for more
        struct timespec ts;
        clock_gettime(CLOCK_REALTIME, &ts);
        ts.tv_sec += DuckPark.car_wait_time;

        int rc = pthread_cond_timedwait(&DuckPark.car_loading_cond,
                                        &DuckPark.lock, &ts);

        if (rc == ETIMEDOUT &&
            DuckPark.passengers_on_loading_car > 0) {
            log_msg("[Time: %ld] Car %d waiting period expired\n",
                   get_cur_time(), car_id);
            break;
        }
    }

    int onboard = DuckPark.passengers_on_loading_car;

    DuckPark.loading_car_id = -1;
    DuckPark.passengers_on_loading_car = 0;

    DuckPark.car_state[car_id] = CAR_RUNNING;
    if (g_mon) {
        g_mon->car_state[car_id] = CAR_RUNNING;
        g_mon->car_onboard[car_id] = onboard;
    }

    // allow another car to load
    pthread_cond_broadcast(&DuckPark.car_loading_cond);
    pthread_mutex_unlock(&DuckPark.lock);

    return onboard;
}

void car_run(int car_id, int onboard) {
    if (onboard <= 0) return;

    log_msg("[Time: %ld] Car %d has departed to ride\n",
           get_cur_time(), car_id);

    sleep(DuckPark.ride_dur);

    log_msg("[Time: %ld] Car %d has returned from the ride\n",
           get_cur_time(), car_id);
}

void car_unload(int car_id, int onboard) {
    if (onboard <= 0) return;

    pthread_mutex_lock(&DuckPark.lock);

    while (DuckPark.cur_unloading_car != car_id && DuckPark.park_is_open)
        pthread_cond_wait(&DuckPark.car_unloading_cond, &DuckPark.lock);

    DuckPark.car_state[car_id] = CAR_UNLOADING;
    if (g_mon) g_mon->car_state[car_id] = CAR_UNLOADING;

    log_msg("[Time: %ld] Car %d has invoked unload()\n",
           get_cur_time(), car_id);

    DuckPark.passengers_unboarded = 0;
    pthread_cond_broadcast(&DuckPark.car_unloading_cond);

    while (DuckPark.passengers_unboarded < onboard &&
           DuckPark.park_is_open) {
        pthread_cond_wait(&DuckPark.car_unloading_cond, &DuckPark.lock);
    }

    DuckPark.car_onboard[car_id] = 0;
    if (g_mon) g_mon->car_onboard[car_id] = 0;

    DuckPark.car_state[car_id] = CAR_WAITING;
    if (g_mon) g_mon->car_state[car_id] = CAR_WAITING;

    DuckPark.cur_unloading_car =
        (DuckPark.cur_unloading_car + 1) % DuckPark.num_cars;

    pthread_cond_broadcast(&DuckPark.car_unloading_cond);
    pthread_mutex_unlock(&DuckPark.lock);
}

// -----------------------------
// Car thread
// -----------------------------

void *car_thread(void *arg) {
    int id = *((int *)arg);
    free(arg);

    while (DuckPark.park_is_open) {
        int onboard = car_load(id);
        if (!DuckPark.park_is_open && onboard == 0) break;

        car_run(id, onboard);
        car_unload(id, onboard);
    }
    return NULL;
}

// -----------------------------
// Monitor process logic
// -----------------------------

const char *car_state_str(int s) {
    switch (s) {
        case CAR_WAITING:   return "WAITING";
        case CAR_LOADING:   return "LOADING";
        case CAR_RUNNING:   return "RUNNING";
        case CAR_UNLOADING: return "UNLOADING";
        default:            return "UNKNOWN";
    }
}

void monitor_loop() {
    while (1) {
        sleep(2);

        int park_open  = g_mon->park_open;
        int tq         = g_mon->ticket_q_len;
        int rq         = g_mon->ride_q_len;
        int exp        = g_mon->passengers_exploring;
        long t         = get_cur_time();

        pthread_mutex_lock(&g_mon->print_lock);
        printf("[Monitor][Time: %ld] SYSTEM STATE =>\n", t);
        printf("  Ticket Queue length: %d\n", tq);
        printf("  Ride Queue length:   %d\n", rq);
        printf("  Passengers exploring: %d\n", exp);
        printf("  Cars:\n");
        for (int i = 0; i < g_mon->num_cars; i++) {
            printf("    Car %d: %s (%d onboard)\n",
                   i,
                   car_state_str(g_mon->car_state[i]),
                   g_mon->car_onboard[i]);
        }
        fflush(stdout);
        pthread_mutex_unlock(&g_mon->print_lock);

        if (!park_open && tq == 0 && rq == 0) {
            log_msg("[Monitor] Park closed and queues empty. Exiting monitor.\n");
            break;
        }
    }
}

// -----------------------------
// main()
// -----------------------------

int main(int argc, char *argv[]) {
    init_park_defaults();

    // Parse CLI options
    int opt;
    while ((opt = getopt(argc, argv, "n:c:p:w:r:t:j:h")) != -1) {
        switch (opt) {
            case 'n': DuckPark.num_passengers = atoi(optarg); break;
            case 'c': DuckPark.num_cars       = atoi(optarg); break;
            case 'p': DuckPark.cap_per_car    = atoi(optarg); break;
            case 'w': DuckPark.car_wait_time  = atoi(optarg); break;
            case 'r': DuckPark.ride_dur       = atoi(optarg); break;
            case 't': DuckPark.park_open_dur  = atoi(optarg); break;
            case 'j': DuckPark.max_ride_queue = atoi(optarg); break;
            case 'h': print_usage(); return 0;
            default:  print_usage(); return 1;
        }
    }

    if (DuckPark.num_cars > MAX_CARS) {
        fprintf(stderr, "Max supported cars is %d. Truncating.\n", MAX_CARS);
        DuckPark.num_cars = MAX_CARS;
    }

    srand(time(NULL));

    // Set up shared monitor region before forking
    init_monitor_shared();

    // Establish shared time base
    struct timeval tv;
    gettimeofday(&tv, NULL);
    g_mon->start_sec = tv.tv_sec;

    // Initialize park state (uses DuckPark.* and g_mon)
    init_park();

    log_msg("- Number of passenger threads: %d\n", DuckPark.num_passengers);
    log_msg("- Number of cars: %d\n", DuckPark.num_cars);
    log_msg("- Capacity per car: %d\n", DuckPark.cap_per_car);
    log_msg("- Car waiting period: %d\n", DuckPark.car_wait_time);
    log_msg("- Car ride duration: %d\n", DuckPark.ride_dur);
    log_msg("- Park duration: %d seconds\n", DuckPark.park_open_dur);
    log_msg("- Max ride queue size: %d\n", DuckPark.max_ride_queue);

    // Fork monitor process (Part 3 requirement: different process + mmap IPC)
    pid_t mpid = fork();
    if (mpid < 0) {
        perror("fork");
        exit(1);
    }
    if (mpid == 0) {
        // Child: monitor only
        monitor_loop();
        _exit(0);
    }

    // Parent: simulation with threads
    pthread_t car_threads[DuckPark.num_cars];
    pthread_t passenger_threads[DuckPark.num_passengers];

    for (int i = 0; i < DuckPark.num_cars; i++) {
        int *id = malloc(sizeof(int));
        *id = i;
        if (pthread_create(&car_threads[i], NULL, car_thread, id) != 0) {
            perror("pthread_create car");
            exit(1);
        }
    }

    for (int i = 0; i < DuckPark.num_passengers; i++) {
        int *id = malloc(sizeof(int));
        *id = i;
        if (pthread_create(&passenger_threads[i], NULL, passenger_thread, id) != 0) {
            perror("pthread_create passenger");
            exit(1);
        }
    }

    // Park remains open for T seconds
    sleep(DuckPark.park_open_dur);

    // Close park and wake everyone
    pthread_mutex_lock(&DuckPark.lock);
    DuckPark.park_is_open = 0;
    if (g_mon) g_mon->park_open = 0;
    pthread_cond_broadcast(&DuckPark.ticket_booth_cond);
    pthread_cond_broadcast(&DuckPark.ride_queue_cond);
    pthread_cond_broadcast(&DuckPark.car_loading_cond);
    pthread_cond_broadcast(&DuckPark.car_unloading_cond);
    pthread_mutex_unlock(&DuckPark.lock);

    log_msg("=========== PARK CLOSED ==========\n");

    // Join all threads
    for (int i = 0; i < DuckPark.num_passengers; i++)
        pthread_join(passenger_threads[i], NULL);
    for (int i = 0; i < DuckPark.num_cars; i++)
        pthread_join(car_threads[i], NULL);

    // Wait for monitor process
    waitpid(mpid, NULL, 0);

    log_msg("Simulation Complete.\n");

    // Cleanup
    pthread_mutex_destroy(&DuckPark.lock);
    pthread_cond_destroy(&DuckPark.ticket_booth_cond);
    pthread_cond_destroy(&DuckPark.ride_queue_cond);
    pthread_cond_destroy(&DuckPark.car_loading_cond);
    pthread_cond_destroy(&DuckPark.car_unloading_cond);

    if (g_mon && g_mon != MAP_FAILED) {
        pthread_mutex_destroy(&g_mon->print_lock);
        munmap(g_mon, sizeof(MonitorState));
    }

    return 0;
}
