#ifndef SCHED_DEMO_H
#define SCHED_DEMO_H

#include <stdint.h>

enum { ROUNDS = 3 };

struct policy {
    int type;
    int priority;
};

struct options {
    int count;
    uint64_t wait_ns;
    struct policy *workers;
    const char *trace;
};

struct sample {
    int thread;
    int round;
    struct policy policy;
    int cpu;
    uint64_t start_ns;
    uint64_t end_ns;
    uint64_t cpu_ns;
};

/* The caller owns options.workers after successful parsing. */
int parse_options(int argc, char **argv, struct options *options);
int write_trace(const char *path, struct sample *samples, int count);

#endif
