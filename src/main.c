#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "comparison.h"
#include "process_benchmark.h"
#include "thread_benchmark.h"

static void print_menu(void)
{
    puts("\n=== Thread vs Process Benchmark ===");
    puts("2. Process Benchmark");
    puts("3. Thread Benchmark");
    puts("4. Compare Processes and Threads");
    puts("5. Exit");
    printf("Select an option: ");
}

int main(void)
{
    char input[64];

    for (;;) {
        char *end = NULL;
        long choice;

        print_menu();
        if (fgets(input, sizeof(input), stdin) == NULL) {
            putchar('\n');
            break;
        }

        if (strchr(input, '\n') == NULL && !feof(stdin)) {
            int character;

            while ((character = getchar()) != '\n' && character != EOF) {
            }
            puts("Please enter a valid menu number.");
            continue;
        }

        choice = strtol(input, &end, 10);
        if (end == input || (*end != '\n' && *end != '\0')) {
            puts("Please enter a valid menu number.");
            continue;
        }

        switch (choice) {
        case 2: {
            struct process_benchmark_result result;
            (void)process_benchmark_run(&result);
            break;
        }
        case 3: {
            struct thread_benchmark_result result;
            (void)thread_benchmark_run(&result);
            break;
        }
        case 4:
            comparison_run();
            break;
        case 5:
            puts("Exiting.");
            return EXIT_SUCCESS;
        default:
            puts("Please choose an option from 2 to 5.");
            break;
        }
    }

    return EXIT_SUCCESS;
}
