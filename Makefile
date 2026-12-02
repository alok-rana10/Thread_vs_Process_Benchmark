CC = gcc
CPPFLAGS ?= -D_POSIX_C_SOURCE=200809L -Iinclude
CFLAGS ?= -std=c11 -Wall -Wextra -Wpedantic -O2
LDFLAGS ?=
THREAD_FLAGS ?= -pthread
LDLIBS ?=

TARGET := build/thread_vs_process_benchmark
SOURCES := src/main.c \
	src/benchmark_utils.c \
	src/process_benchmark.c \
	src/thread_benchmark.c \
	src/comparison.c \
	src/memory_monitor.c

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(SOURCES) include/benchmark_utils.h include/process_benchmark.h include/thread_benchmark.h include/comparison.h include/memory_monitor.h
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(THREAD_FLAGS) $(SOURCES) -o $@ $(LDFLAGS) $(LDLIBS) $(THREAD_FLAGS)

clean:
	rm -rf build
