#ifndef MEMORY_MONITOR_H
#define MEMORY_MONITOR_H

#include <sys/types.h>

int memory_monitor_read_rss_kb(pid_t pid, unsigned long *rss_kb);

#endif
