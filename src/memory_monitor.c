#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "memory_monitor.h"

int memory_monitor_read_rss_kb(pid_t pid, unsigned long *rss_kb)
{
    char path[64];
    char line[256];
    FILE *status_file;
    int path_length;

    if (rss_kb == NULL || pid <= 0) {
        errno = EINVAL;
        return -1;
    }

    path_length = snprintf(path, sizeof(path), "/proc/%ld/status", (long)pid);
    if (path_length < 0 || (size_t)path_length >= sizeof(path)) {
        errno = ERANGE;
        return -1;
    }

    status_file = fopen(path, "r");
    if (status_file == NULL) {
        return -1;
    }

    errno = 0;
    while (fgets(line, sizeof(line), status_file) != NULL) {
        if (strncmp(line, "VmRSS:", 6) == 0) {
            char *value_start = line + 6;
            char *end = NULL;
            unsigned long value;

            errno = 0;
            value = strtoul(value_start, &end, 10);
            if (errno != 0 || end == value_start || value == ULONG_MAX) {
                int saved_errno = errno == 0 ? EINVAL : errno;
                fclose(status_file);
                errno = saved_errno;
                return -1;
            }

            if (fclose(status_file) == EOF) {
                return -1;
            }
            *rss_kb = value;
            return 0;
        }
    }

    if (ferror(status_file)) {
        int saved_errno = errno == 0 ? EIO : errno;
        fclose(status_file);
        errno = saved_errno;
        return -1;
    }

    fclose(status_file);
    errno = EIO;
    return -1;
}
