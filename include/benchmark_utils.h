#ifndef BENCHMARK_UTILS_H
#define BENCHMARK_UTILS_H

#include <time.h>

int benchmark_read_positive_number(const char *prompt, long minimum,
                                  long maximum, long *value);
int benchmark_elapsed_nanoseconds(const struct timespec *start,
                                  const struct timespec *end,
                                  long long *elapsed);

#endif
