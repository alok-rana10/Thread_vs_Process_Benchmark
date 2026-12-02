#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "benchmark_utils.h"
#include "memory_monitor.h"
#include "thread_benchmark.h"

#define MAX_THREADS 64
#define MAX_ROUND_TRIPS 10000

struct thread_data {
    pthread_t thread_id;
    pthread_mutex_t mutex;
    pthread_cond_t request_condition;
    pthread_cond_t response_condition;
    unsigned long request_count;
    unsigned long response_count;
    int ready;
    int stop;
    int worker_error;
};

static void report_pthread_error(const char *operation, int error_code)
{
    fprintf(stderr, "%s: %s\n", operation, strerror(error_code));
}

static void unlock_mutex(pthread_mutex_t *mutex, const char *operation)
{
    int result = pthread_mutex_unlock(mutex);

    if (result != 0) {
        report_pthread_error(operation, result);
    }
}

static void report_worker_failure(struct thread_data *data, int error_code,
                                  const char *operation)
{
    int result;

    data->worker_error = error_code;
    report_pthread_error(operation, error_code);
    result = pthread_cond_broadcast(&data->response_condition);
    if (result != 0) {
        report_pthread_error("pthread_cond_broadcast(response)", result);
    }
}

static void *ping_pong_worker(void *argument)
{
    struct thread_data *data = argument;
    int result = pthread_mutex_lock(&data->mutex);

    if (result != 0) {
        report_pthread_error("pthread_mutex_lock(worker)", result);
        return NULL;
    }

    data->ready = 1;
    result = pthread_cond_signal(&data->response_condition);
    if (result != 0) {
        report_worker_failure(data, result, "pthread_cond_signal(ready)");
    }

    while (!data->stop && data->worker_error == 0) {
        while (data->request_count == data->response_count && !data->stop
               && data->worker_error == 0) {
            result = pthread_cond_wait(&data->request_condition, &data->mutex);
            if (result != 0) {
                report_worker_failure(data, result,
                                      "pthread_cond_wait(request)");
            }
        }

        if (data->stop || data->worker_error != 0) {
            break;
        }

        data->response_count = data->request_count;
        result = pthread_cond_signal(&data->response_condition);
        if (result != 0) {
            report_worker_failure(data, result,
                                  "pthread_cond_signal(response)");
        }
    }

    result = pthread_mutex_unlock(&data->mutex);
    if (result != 0) {
        report_pthread_error("pthread_mutex_unlock(worker)", result);
    }
    return NULL;
}

static int initialize_thread_data(struct thread_data *data)
{
    int result = pthread_mutex_init(&data->mutex, NULL);

    if (result != 0) {
        report_pthread_error("pthread_mutex_init", result);
        return -1;
    }

    result = pthread_cond_init(&data->request_condition, NULL);
    if (result != 0) {
        report_pthread_error("pthread_cond_init(request)", result);
        result = pthread_mutex_destroy(&data->mutex);
        if (result != 0) {
            report_pthread_error("pthread_mutex_destroy", result);
        }
        return -1;
    }

    result = pthread_cond_init(&data->response_condition, NULL);
    if (result != 0) {
        report_pthread_error("pthread_cond_init(response)", result);
        result = pthread_cond_destroy(&data->request_condition);
        if (result != 0) {
            report_pthread_error("pthread_cond_destroy(request)", result);
        }
        result = pthread_mutex_destroy(&data->mutex);
        if (result != 0) {
            report_pthread_error("pthread_mutex_destroy", result);
        }
        return -1;
    }

    data->request_count = 0;
    data->response_count = 0;
    data->ready = 0;
    data->stop = 0;
    data->worker_error = 0;
    return 0;
}

static int wait_until_ready(struct thread_data *data)
{
    int result = pthread_mutex_lock(&data->mutex);

    if (result != 0) {
        report_pthread_error("pthread_mutex_lock", result);
        return -1;
    }

    while (!data->ready && data->worker_error == 0) {
        result = pthread_cond_wait(&data->response_condition, &data->mutex);
        if (result != 0) {
            report_pthread_error("pthread_cond_wait(ready)", result);
            unlock_mutex(&data->mutex, "pthread_mutex_unlock");
            return -1;
        }
    }

    if (data->worker_error != 0) {
        report_pthread_error("thread startup", data->worker_error);
        unlock_mutex(&data->mutex, "pthread_mutex_unlock");
        return -1;
    }

    result = pthread_mutex_unlock(&data->mutex);
    if (result != 0) {
        report_pthread_error("pthread_mutex_unlock", result);
        return -1;
    }
    return 0;
}

static int measure_thread_round_trips(struct thread_data *data, long rounds,
                                     long long *elapsed_ns)
{
    struct timespec start;
    struct timespec end;
    long round;
    int result = pthread_mutex_lock(&data->mutex);

    if (result != 0) {
        report_pthread_error("pthread_mutex_lock", result);
        return -1;
    }

    if (clock_gettime(CLOCK_MONOTONIC, &start) == -1) {
        perror("clock_gettime");
        unlock_mutex(&data->mutex, "pthread_mutex_unlock");
        return -1;
    }

    for (round = 0; round < rounds; round++) {
        data->request_count++;
        result = pthread_cond_signal(&data->request_condition);
        if (result != 0) {
            report_pthread_error("pthread_cond_signal(request)", result);
            unlock_mutex(&data->mutex, "pthread_mutex_unlock");
            return -1;
        }

        while (data->response_count < data->request_count
               && data->worker_error == 0) {
            result = pthread_cond_wait(&data->response_condition, &data->mutex);
            if (result != 0) {
                report_pthread_error("pthread_cond_wait(response)", result);
                unlock_mutex(&data->mutex, "pthread_mutex_unlock");
                return -1;
            }
        }

        if (data->worker_error != 0) {
            report_pthread_error("ping-pong worker", data->worker_error);
            unlock_mutex(&data->mutex, "pthread_mutex_unlock");
            return -1;
        }
    }

    if (clock_gettime(CLOCK_MONOTONIC, &end) == -1) {
        perror("clock_gettime");
        unlock_mutex(&data->mutex, "pthread_mutex_unlock");
        return -1;
    }

    if (benchmark_elapsed_nanoseconds(&start, &end, elapsed_ns) == -1) {
        perror("calculate elapsed time");
        unlock_mutex(&data->mutex, "pthread_mutex_unlock");
        return -1;
    }

    result = pthread_mutex_unlock(&data->mutex);
    if (result != 0) {
        report_pthread_error("pthread_mutex_unlock", result);
        return -1;
    }
    return 0;
}

static int stop_join_and_destroy(struct thread_data *threads,
                                 size_t initialized, size_t created)
{
    size_t index;
    int failed = 0;
    int join_failed = 0;

    for (index = 0; index < created; index++) {
        int result = pthread_mutex_lock(&threads[index].mutex);

        if (result != 0) {
            report_pthread_error("pthread_mutex_lock(stop)", result);
            failed = 1;
            continue;
        }

        threads[index].stop = 1;
        result = pthread_cond_signal(&threads[index].request_condition);
        if (result != 0) {
            report_pthread_error("pthread_cond_signal(stop)", result);
            failed = 1;
        }
        result = pthread_mutex_unlock(&threads[index].mutex);
        if (result != 0) {
            report_pthread_error("pthread_mutex_unlock(stop)", result);
            failed = 1;
        }
    }

    for (index = 0; index < created; index++) {
        int result = pthread_join(threads[index].thread_id, NULL);

        if (result != 0) {
            report_pthread_error("pthread_join", result);
            failed = 1;
            join_failed = 1;
        }
    }

    if (!join_failed) {
        for (index = 0; index < initialized; index++) {
            int result =
                pthread_cond_destroy(&threads[index].response_condition);

            if (result != 0) {
                report_pthread_error("pthread_cond_destroy(response)", result);
                failed = 1;
            }
            result = pthread_cond_destroy(&threads[index].request_condition);
            if (result != 0) {
                report_pthread_error("pthread_cond_destroy(request)", result);
                failed = 1;
            }
            result = pthread_mutex_destroy(&threads[index].mutex);
            if (result != 0) {
                report_pthread_error("pthread_mutex_destroy", result);
                failed = 1;
            }
        }
    }

    return failed ? -1 : 0;
}

int thread_benchmark_run(struct thread_benchmark_result *result)
{
    struct thread_data threads[MAX_THREADS];
    long long creation_times_ns[MAX_THREADS];
    long long round_trip_times_ns[MAX_THREADS];
    unsigned long rss_before_kb;
    unsigned long rss_after_kb;
    long thread_count_input;
    long round_trips;
    long long total_creation_ns = 0;
    long long total_round_trip_ns = 0;
    size_t initialized = 0;
    size_t created = 0;
    size_t index;
    int failed = 0;

    if (result == NULL) {
        fputs("Thread benchmark result pointer is NULL.\n", stderr);
        return -1;
    }

    puts("\n--- Thread Benchmark ---");
    if (benchmark_read_positive_number("Number of threads (1-64): ", 1,
                                       MAX_THREADS, &thread_count_input) == -1
        || benchmark_read_positive_number(
               "Condition-variable round trips per thread (1-10000): ", 1,
               MAX_ROUND_TRIPS, &round_trips) == -1) {
        return -1;
    }

    if (memory_monitor_read_rss_kb(getpid(), &rss_before_kb) == -1) {
        perror("read process RSS before thread creation");
        return -1;
    }

    for (index = 0; index < (size_t)thread_count_input; index++) {
        struct timespec start;
        struct timespec end;
        int result;

        if (initialize_thread_data(&threads[index]) == -1) {
            failed = 1;
            break;
        }
        initialized++;

        if (clock_gettime(CLOCK_MONOTONIC, &start) == -1) {
            perror("clock_gettime");
            failed = 1;
            break;
        }

        result = pthread_create(&threads[index].thread_id, NULL,
                                ping_pong_worker, &threads[index]);
        if (result != 0) {
            report_pthread_error("pthread_create", result);
            failed = 1;
            break;
        }
        created++;

        if (clock_gettime(CLOCK_MONOTONIC, &end) == -1
            || benchmark_elapsed_nanoseconds(&start, &end,
                                             &creation_times_ns[index]) == -1) {
            perror("measure pthread_create duration");
            failed = 1;
            break;
        }
        total_creation_ns += creation_times_ns[index];
    }

    if (!failed) {
        for (index = 0; index < created; index++) {
            if (wait_until_ready(&threads[index]) == -1) {
                failed = 1;
                break;
            }
        }
    }

    if (!failed && memory_monitor_read_rss_kb(getpid(), &rss_after_kb) == -1) {
        perror("read process RSS after thread creation");
        failed = 1;
    }

    if (!failed) {
        puts("\nThread measurements:");
        puts(" Thread    pthread_create (us)   Condvar round-trip (us)");
        for (index = 0; index < created; index++) {
            if (measure_thread_round_trips(&threads[index], round_trips,
                                           &round_trip_times_ns[index]) == -1) {
                failed = 1;
                break;
            }
            total_round_trip_ns += round_trip_times_ns[index];
            printf("%-9zu %-22.3f %.3f\n", index + 1,
                   (double)creation_times_ns[index] / 1000.0,
                   (double)round_trip_times_ns[index]
                       / (double)round_trips / 1000.0);
        }
    }

    if (stop_join_and_destroy(threads, initialized, created) == -1) {
        failed = 1;
    }

    if (failed) {
        puts("Thread benchmark did not complete; no summary is available.");
        return -1;
    }

    result->thread_count = created;
    result->average_creation_ns = (double)total_creation_ns / (double)created;
    result->average_round_trip_ns = (double)total_round_trip_ns
        / (double)created / (double)round_trips;
    result->rss_change_per_thread_kb =
        ((double)rss_after_kb - (double)rss_before_kb) / (double)created;

    printf("\nSummary (%zu thread%s):\n", created,
           created == 1 ? "" : "s");
    printf("Average pthread_create() duration: %.3f us per thread\n",
           result->average_creation_ns / 1000.0);
    printf("Average condition-variable round-trip latency: %.3f us per "
           "exchange\n",
           result->average_round_trip_ns / 1000.0);
    printf("Process RSS before thread creation: %lu KiB\n", rss_before_kb);
    printf("Process RSS with threads created: %lu KiB\n", rss_after_kb);
    printf("Resident-memory change: %+lld KiB; change/thread: %+.1f KiB "
           "(roughly apportioned)\n",
           (long long)rss_after_kb - (long long)rss_before_kb,
           result->rss_change_per_thread_kb);
    puts("Note: threads share one address space; these are process-wide RSS "
         "readings, not per-thread memory. Condition-variable round-trip "
         "latency includes synchronization and scheduling, not just context "
         "switch time.");
    return 0;
}
