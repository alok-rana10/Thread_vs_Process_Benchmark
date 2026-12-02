#ifndef THREAD_BENCHMARK_H
#define THREAD_BENCHMARK_H

#include <stddef.h>

struct thread_benchmark_result {
    size_t thread_count;
    double average_creation_ns;
    double average_round_trip_ns;
    double rss_change_per_thread_kb;
};

int thread_benchmark_run(struct thread_benchmark_result *result);

#endif
