#include "demo.h"

#include <inttypes.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int compare_samples(const void *a, const void *b)
{
    const struct sample *left = a, *right = b;
    if (left->start_ns != right->start_ns)
        return left->start_ns < right->start_ns ? -1 : 1;
    if (left->thread != right->thread)
        return left->thread - right->thread;
    return left->round - right->round;
}

int write_trace(const char *path, struct sample *samples, int count)
{
    size_t total = (size_t)count * ROUNDS;
    qsort(samples, total, sizeof(*samples), compare_samples);

    FILE *out = strcmp(path, "-") == 0 ? stdout : fopen(path, "w");
    if (!out) {
        perror(path);
        return -1;
    }
    fputs("thread,round,policy,priority,cpu,start_ns,end_ns,cpu_ns\n", out);
    for (size_t i = 0; i < total && !ferror(out); i++) {
        const struct sample *s = &samples[i];
        fprintf(out, "%d,%d,%s,%d,%d,%" PRIu64 ",%" PRIu64 ",%" PRIu64 "\n",
                s->thread, s->round, s->policy.type == SCHED_FIFO ? "FIFO" : "NORMAL",
                s->policy.priority, s->cpu, s->start_ns, s->end_ns, s->cpu_ns);
    }
    int error = ferror(out);
    int status = out == stdout ? fflush(out) : fclose(out);
    if (error || status) {
        fprintf(stderr, "Cannot write trace to %s\n", path);
        return -1;
    }
    return 0;
}
