#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "benchmark_utils.h"
#include "memory_monitor.h"
#include "process_benchmark.h"

#define MAX_CHILD_PROCESSES 64
#define MAX_ROUND_TRIPS 10000

struct child_process {
    pid_t pid;
    int parent_to_child;
    int child_to_parent;
};

static int read_byte(int fd, char *byte)
{
    ssize_t result;

    do {
        result = read(fd, byte, 1);
    } while (result == -1 && errno == EINTR);

    if (result == 1) {
        return 0;
    }
    if (result == 0) {
        errno = EPIPE;
    }
    return -1;
}

static int write_byte(int fd, char byte)
{
    ssize_t result;

    do {
        result = write(fd, &byte, 1);
    } while (result == -1 && errno == EINTR);

    if (result == 1) {
        return 0;
    }
    if (result == 0) {
        errno = EPIPE;
    }
    return -1;
}

static void close_child_descriptors(const struct child_process *children,
                                    size_t count)
{
    size_t index;

    for (index = 0; index < count; index++) {
        close(children[index].parent_to_child);
        close(children[index].child_to_parent);
    }
}

static void child_ping_pong(int parent_to_child, int child_to_parent,
                            const struct child_process *children,
                            size_t child_count, long round_trips)
{
    char byte;
    long round;

    close_child_descriptors(children, child_count);

    for (round = 0; round < round_trips; round++) {
        if (read_byte(parent_to_child, &byte) == -1
            || write_byte(child_to_parent, byte) == -1) {
            _exit(EXIT_FAILURE);
        }
    }

    close(parent_to_child);
    close(child_to_parent);
    _exit(EXIT_SUCCESS);
}

static void close_parent_descriptors(struct child_process *children,
                                     size_t count)
{
    size_t index;

    for (index = 0; index < count; index++) {
        if (children[index].parent_to_child >= 0) {
            close(children[index].parent_to_child);
            children[index].parent_to_child = -1;
        }
        if (children[index].child_to_parent >= 0) {
            close(children[index].child_to_parent);
            children[index].child_to_parent = -1;
        }
    }
}

static int reap_children(struct child_process *children, size_t count,
                         int terminate)
{
    size_t index;
    int reap_failed = 0;

    if (terminate) {
        for (index = 0; index < count; index++) {
            if (children[index].pid > 0
                && kill(children[index].pid, SIGTERM) == -1
                && errno != ESRCH) {
                perror("kill child during cleanup");
                reap_failed = 1;
            }
        }
    }

    for (index = 0; index < count; index++) {
        if (children[index].pid > 0) {
            int status;
            pid_t result;

            do {
                result = waitpid(children[index].pid, &status, 0);
            } while (result == -1 && errno == EINTR);
            if (result == -1) {
                perror("waitpid");
                reap_failed = 1;
            } else if (!terminate
                       && (!WIFEXITED(status) || WEXITSTATUS(status) != 0)) {
                fprintf(stderr, "Child process %ld exited unsuccessfully.\n",
                        (long)children[index].pid);
                reap_failed = 1;
            }
            children[index].pid = -1;
        }
    }
    return reap_failed ? -1 : 0;
}

static int create_child(struct child_process *children, size_t child_count,
                        long round_trips, long long *creation_ns)
{
    int to_child[2] = {-1, -1};
    int from_child[2] = {-1, -1};
    struct timespec start;
    struct timespec end;
    pid_t pid;

    if (pipe(to_child) == -1) {
        return -1;
    }
    if (pipe(from_child) == -1) {
        int saved_errno = errno;
        close(to_child[0]);
        close(to_child[1]);
        errno = saved_errno;
        return -1;
    }

    if (clock_gettime(CLOCK_MONOTONIC, &start) == -1) {
        int saved_errno = errno;
        close(to_child[0]);
        close(to_child[1]);
        close(from_child[0]);
        close(from_child[1]);
        errno = saved_errno;
        return -1;
    }

    pid = fork();
    if (pid == -1) {
        int saved_errno = errno;
        close(to_child[0]);
        close(to_child[1]);
        close(from_child[0]);
        close(from_child[1]);
        errno = saved_errno;
        return -1;
    }

    if (pid == 0) {
        close(to_child[1]);
        close(from_child[0]);
        child_ping_pong(to_child[0], from_child[1], children, child_count,
                        round_trips);
    }

    if (clock_gettime(CLOCK_MONOTONIC, &end) == -1
        || benchmark_elapsed_nanoseconds(&start, &end, creation_ns) == -1) {
        int saved_errno = errno;
        pid_t wait_result;

        close(to_child[0]);
        close(to_child[1]);
        close(from_child[0]);
        close(from_child[1]);
        if (kill(pid, SIGTERM) == -1 && errno != ESRCH) {
            perror("kill child after timing failure");
        }
        do {
            wait_result = waitpid(pid, NULL, 0);
        } while (wait_result == -1 && errno == EINTR);
        if (wait_result == -1 && errno != ECHILD) {
            perror("waitpid after timing failure");
        }
        errno = saved_errno;
        return -1;
    }

    close(to_child[0]);
    close(from_child[1]);
    children[child_count].pid = pid;
    children[child_count].parent_to_child = to_child[1];
    children[child_count].child_to_parent = from_child[0];
    return 0;
}

static int measure_round_trips(struct child_process *child, long rounds,
                               long long *elapsed_ns)
{
    struct timespec start;
    struct timespec end;
    long round;
    char byte = 'P';

    if (clock_gettime(CLOCK_MONOTONIC, &start) == -1) {
        return -1;
    }

    for (round = 0; round < rounds; round++) {
        if (write_byte(child->parent_to_child, byte) == -1
            || read_byte(child->child_to_parent, &byte) == -1) {
            return -1;
        }
    }

    if (clock_gettime(CLOCK_MONOTONIC, &end) == -1) {
        return -1;
    }
    return benchmark_elapsed_nanoseconds(&start, &end, elapsed_ns);
}

int process_benchmark_run(struct process_benchmark_result *result)
{
    struct child_process children[MAX_CHILD_PROCESSES];
    unsigned long rss_values[MAX_CHILD_PROCESSES];
    long child_count_input;
    long round_trips;
    long long total_creation_ns = 0;
    long long total_round_trip_ns = 0;
    unsigned long total_rss_kb = 0;
    size_t created = 0;
    size_t index;
    int failed = 0;
    struct sigaction ignore_sigpipe;
    struct sigaction previous_sigpipe;

    if (result == NULL) {
        fputs("Process benchmark result pointer is NULL.\n", stderr);
        return -1;
    }

    for (index = 0; index < MAX_CHILD_PROCESSES; index++) {
        children[index].pid = -1;
        children[index].parent_to_child = -1;
        children[index].child_to_parent = -1;
    }

    puts("\n--- Process Benchmark ---");
    if (benchmark_read_positive_number("Number of child processes (1-64): ", 1,
                                       MAX_CHILD_PROCESSES,
                                       &child_count_input) == -1
        || benchmark_read_positive_number(
               "Pipe round trips per child (1-10000): ", 1,
               MAX_ROUND_TRIPS, &round_trips) == -1) {
        return -1;
    }

    ignore_sigpipe.sa_handler = SIG_IGN;
    ignore_sigpipe.sa_flags = 0;
    if (sigemptyset(&ignore_sigpipe.sa_mask) == -1
        || sigaction(SIGPIPE, &ignore_sigpipe, &previous_sigpipe) == -1) {
        perror("configure SIGPIPE handling");
        return -1;
    }

    for (index = 0; index < (size_t)child_count_input; index++) {
        long long creation_ns;

        if (create_child(children, created, round_trips, &creation_ns) == -1) {
            perror("create child process");
            failed = 1;
            break;
        }
        total_creation_ns += creation_ns;
        created++;
    }

    if (!failed) {
        for (index = 0; index < created; index++) {
            if (memory_monitor_read_rss_kb(children[index].pid,
                                           &rss_values[index]) == -1) {
                perror("read child RSS from /proc");
                failed = 1;
                break;
            }
            total_rss_kb += rss_values[index];
        }
    }

    if (!failed) {
        puts("\nChild process measurements:");
        puts(" PID       RSS (KiB)   Pipe round-trip (us)");
        for (index = 0; index < created; index++) {
            long long child_round_trip_ns;

            if (measure_round_trips(&children[index], round_trips,
                                    &child_round_trip_ns) == -1) {
                perror("measure pipe round-trip");
                failed = 1;
                break;
            }
            total_round_trip_ns += child_round_trip_ns;
            printf("%-9ld %-11lu %.3f\n", (long)children[index].pid,
                   rss_values[index],
                   (double)child_round_trip_ns / (double)round_trips / 1000.0);
        }
    }

    close_parent_descriptors(children, created);
    if (reap_children(children, created, failed) == -1) {
        failed = 1;
    }
    if (sigaction(SIGPIPE, &previous_sigpipe, NULL) == -1) {
        perror("restore SIGPIPE handling");
        failed = 1;
    }

    if (failed) {
        puts("Process benchmark did not complete; no summary is available.");
        return -1;
    }

    result->child_count = created;
    result->average_creation_ns = (double)total_creation_ns / (double)created;
    result->average_round_trip_ns = (double)total_round_trip_ns
        / (double)created / (double)round_trips;
    result->average_rss_kb = (double)total_rss_kb / (double)created;

    printf("\nSummary (%zu child process%s):\n", created,
           created == 1 ? "" : "es");
    printf("Average fork() creation time: %.3f us per child\n",
           result->average_creation_ns / 1000.0);
    printf("Average pipe round-trip latency: %.3f us per exchange\n",
           result->average_round_trip_ns / 1000.0);
    printf("Average child resident memory (RSS): %.1f KiB\n",
           result->average_rss_kb);
    printf("Sum of child RSS readings: %lu KiB (RSS may include shared pages)\n",
           total_rss_kb);
    puts("Note: pipe round-trip latency is a communication-based estimate, not "
         "a direct context-switch-time measurement.");
    return 0;
}
