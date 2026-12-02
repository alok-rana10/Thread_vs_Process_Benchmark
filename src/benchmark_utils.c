#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "benchmark_utils.h"

int benchmark_read_positive_number(const char *prompt, long minimum,
                                   long maximum, long *value)
{
    char input[64];

    for (;;) {
        char *end = NULL;
        long parsed;

        printf("%s", prompt);
        if (fgets(input, sizeof(input), stdin) == NULL) {
            if (feof(stdin)) {
                putchar('\n');
            } else {
                perror("fgets");
            }
            return -1;
        }

        if (strchr(input, '\n') == NULL && !feof(stdin)) {
            int character;

            while ((character = getchar()) != '\n' && character != EOF) {
            }
            printf("Enter a whole number from %ld to %ld.\n", minimum, maximum);
            continue;
        }

        errno = 0;
        parsed = strtol(input, &end, 10);
        while (*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n') {
            end++;
        }

        if (errno == 0 && end != input && *end == '\0'
            && parsed >= minimum && parsed <= maximum) {
            *value = parsed;
            return 0;
        }

        printf("Enter a whole number from %ld to %ld.\n", minimum, maximum);
    }
}

static int timespec_to_nanoseconds(const struct timespec *time,
                                   long long *nanoseconds)
{
    if (time->tv_sec > LLONG_MAX / 1000000000LL
        || time->tv_sec < LLONG_MIN / 1000000000LL) {
        errno = ERANGE;
        return -1;
    }

    *nanoseconds = (long long)time->tv_sec * 1000000000LL + time->tv_nsec;
    return 0;
}

int benchmark_elapsed_nanoseconds(const struct timespec *start,
                                  const struct timespec *end,
                                  long long *elapsed)
{
    long long start_ns;
    long long end_ns;

    if (timespec_to_nanoseconds(start, &start_ns) == -1
        || timespec_to_nanoseconds(end, &end_ns) == -1) {
        return -1;
    }

    *elapsed = end_ns - start_ns;
    if (*elapsed < 0) {
        errno = EDOM;
        return -1;
    }
    return 0;
}
