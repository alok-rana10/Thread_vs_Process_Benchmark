#include <stdio.h>

#include "comparison.h"
#include "process_benchmark.h"
#include "thread_benchmark.h"

static void print_metric_row(const char *label, double process_value,
                             double thread_value)
{
    double difference = thread_value - process_value;

    printf("%-38s %12.3f %12.3f %+12.3f ", label, process_value,
           thread_value, difference);
    if (process_value > 0.0 && thread_value >= 0.0) {
        printf("%+10.2f%%\n", difference / process_value * 100.0);
    } else {
        puts("       n/a");
    }
}

static void interpret_timing(const char *name, double process_value,
                             double thread_value)
{
    if (process_value < thread_value) {
        printf("Observed lower %s for processes in this run.\n", name);
    } else if (thread_value < process_value) {
        printf("Observed lower %s for threads in this run.\n", name);
    } else {
        printf("Observed equal %s at the displayed precision.\n", name);
    }
}

void comparison_run(void)
{
    struct process_benchmark_result process_result;
    struct thread_benchmark_result thread_result;
    double process_creation_us;
    double thread_creation_us;
    double process_round_trip_us;
    double thread_round_trip_us;

    puts("\n--- Comparative Benchmark ---");
    puts("This option runs both benchmarks now; enter each benchmark's "
         "configuration when prompted.");

    if (process_benchmark_run(&process_result) == -1) {
        puts("Comparison stopped because the process benchmark did not "
             "complete.");
        return;
    }

    if (thread_benchmark_run(&thread_result) == -1) {
        puts("Comparison stopped because the thread benchmark did not "
             "complete.");
        return;
    }

    process_creation_us = process_result.average_creation_ns / 1000.0;
    thread_creation_us = thread_result.average_creation_ns / 1000.0;
    process_round_trip_us = process_result.average_round_trip_ns / 1000.0;
    thread_round_trip_us = thread_result.average_round_trip_ns / 1000.0;

    printf("\nComparison samples: %zu processes, %zu threads\n",
           process_result.child_count, thread_result.thread_count);
    puts("Metric                                      Process       Thread"
         "       Thread - Process     Change");
    print_metric_row("Creation time per worker (us)", process_creation_us,
                     thread_creation_us);
    print_metric_row("Communication/sync round trip (us)", process_round_trip_us,
                     thread_round_trip_us);
    print_metric_row("RSS estimate per worker (KiB)",
                     process_result.average_rss_kb,
                     thread_result.rss_change_per_thread_kb);

    puts("\nInterpretation from these measurements:");
    interpret_timing("creation time", process_creation_us, thread_creation_us);
    interpret_timing("round-trip latency", process_round_trip_us,
                      thread_round_trip_us);
    if (thread_result.rss_change_per_thread_kb < 0.0) {
        puts("The thread-run process RSS decreased relative to its baseline; "
             "this can reflect measurement noise, so no memory winner is "
             "inferred.");
    } else if (thread_result.rss_change_per_thread_kb
               < process_result.average_rss_kb) {
        puts("The thread run showed a lower per-worker RSS estimate, but this "
             "is not a like-for-like memory measure.");
    } else {
        puts("The process RSS estimate was no higher than the thread estimate, "
             "but this is not a like-for-like memory measure.");
    }

    puts("Percent changes use the process value as the baseline. The memory "
         "row compares average child RSS with per-thread process RSS change; "
         "it is approximate, and shared pages and RSS sampling affect it.");
    puts("Pipe and condition-variable round trips include communication, "
         "synchronization, and scheduling effects. They are latency estimates, "
         "not direct context-switch-time measurements.");
}
