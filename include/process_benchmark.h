#ifndef PROCESS_BENCHMARK_H
#define PROCESS_BENCHMARK_H

#include <stddef.h>

struct process_benchmark_result {
    size_t child_count;
    double average_creation_ns;
    double average_round_trip_ns;
    double average_rss_kb;
};

int process_benchmark_run(struct process_benchmark_result *result);

#endif
