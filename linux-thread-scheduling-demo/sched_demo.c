#define _GNU_SOURCE
#include "demo.h"

#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

struct start_gate {
    pthread_mutex_t lock;
    pthread_cond_t changed;
    int remaining;
    bool cancelled;
    uint64_t origin;
};

struct worker {
    int id;
    int cpu;
    pthread_t thread;
    const struct options *options;
    struct start_gate *gate;
    struct sample *samples;
    int error;
};

/* Invalid synchronization objects cannot be recovered by another worker. */
static void check(int error, const char *operation)
{
    if (error) {
        fprintf(stderr, "%s: %s\n", operation, strerror(error));
        exit(EXIT_FAILURE);
    }
}

static int read_ns(clockid_t clock, uint64_t *ns)
{
    struct timespec stamp;
    if (clock_gettime(clock, &stamp) != 0)
        return errno ? errno : EIO;
    *ns = (uint64_t)stamp.tv_sec * UINT64_C(1000000000) + (uint64_t)stamp.tv_nsec;
    return 0;
}

/*
 * A one-shot barrier that can also cancel. A fixed-size pthread barrier
 * would strand early workers if a later pthread_create failed. A NULL
 * error argument cancels startup on behalf of a missing worker.
 */
static bool arrive(struct start_gate *gate, int *error)
{
    check(pthread_mutex_lock(&gate->lock), "lock start gate");
    if (error && !*error && !gate->cancelled && --gate->remaining == 0)
        *error = read_ns(CLOCK_MONOTONIC, &gate->origin);
    if (!error || *error)
        gate->cancelled = true;

    if (gate->cancelled || !gate->remaining)
        check(pthread_cond_broadcast(&gate->changed), "release start gate");
    while (!gate->cancelled && gate->remaining)
        check(pthread_cond_wait(&gate->changed, &gate->lock), "wait for start");

    bool ready = !gate->cancelled;
    check(pthread_mutex_unlock(&gate->lock), "unlock start gate");
    return ready;
}

static int busy_wait(uint64_t duration, uint64_t origin, struct sample *sample)
{
    uint64_t start, end, cpu_start = 0, cpu_end;
    int error = read_ns(CLOCK_MONOTONIC, &start);
    if (error)
        return error;
    if (sample && (error = read_ns(CLOCK_THREAD_CPUTIME_ID, &cpu_start)))
        return error;

    do {
        error = read_ns(CLOCK_MONOTONIC, &end);
        if (error)
            return error;
    } while (end - start < duration);

    if (sample) {
        if ((error = read_ns(CLOCK_THREAD_CPUTIME_ID, &cpu_end)) ||
            (error = read_ns(CLOCK_MONOTONIC, &end)))
            return error;
        sample->start_ns = start - origin;
        sample->end_ns = end - origin;
        sample->cpu_ns = cpu_end - cpu_start;
    }
    return 0;
}

static void *run(void *arg)
{
    struct worker *w = arg;
    struct policy policy = w->options->workers[w->id];
    int cpu = sched_getcpu();
    int actual;
    struct sched_param params;

    if (cpu < 0)
        w->error = errno;
    else if (cpu != w->cpu)
        w->error = EINVAL;
    else {
        w->error = pthread_getschedparam(pthread_self(), &actual, &params);
        if (!w->error && (actual != policy.type || params.sched_priority != policy.priority))
            w->error = EINVAL;
    }
    if (!arrive(w->gate, &w->error))
        return NULL;

    for (int i = 0; i < ROUNDS; i++) {
        struct sample *sample = w->samples ? &w->samples[i] : NULL;
        if (sample) {
            *sample = (struct sample){ .thread = w->id, .round = i + 1,
                                       .policy = policy, .cpu = cpu };
        } else if (printf("Thread %d is running\n", w->id) < 0 || fflush(stdout) != 0) {
            w->error = EIO;
            break;
        }
        w->error = busy_wait(w->options->wait_ns, w->gate->origin, sample);
        if (w->error)
            break;
    }
    return NULL;
}

static int start(struct worker *w)
{
    pthread_attr_t attr;
    struct policy spec = w->options->workers[w->id];
    struct sched_param params = { .sched_priority = spec.priority };
    int error = pthread_attr_init(&attr);
    if (error)
        return error;

    error = pthread_attr_setinheritsched(&attr, PTHREAD_EXPLICIT_SCHED);
    if (!error)
        error = pthread_attr_setschedpolicy(&attr, spec.type);
    if (!error)
        error = pthread_attr_setschedparam(&attr, &params);
    if (!error)
        error = pthread_create(&w->thread, &attr, run, w);
    check(pthread_attr_destroy(&attr), "destroy thread attributes");
    return error;
}

static int pin_to_one_cpu(void)
{
    /* New threads inherit this mask. CPU 0 is not available in every cpuset. */
    cpu_set_t mask;
    if (sched_getaffinity(0, sizeof(mask), &mask) != 0)
        return -1;
    for (int cpu = 0; cpu < CPU_SETSIZE; cpu++) {
        if (CPU_ISSET(cpu, &mask)) {
            CPU_ZERO(&mask);
            CPU_SET(cpu, &mask);
            return sched_setaffinity(0, sizeof(mask), &mask) == 0 ? cpu : -1;
        }
    }
    errno = EINVAL;
    return -1;
}

static int experiment(const struct options *opt, int cpu, struct worker *workers,
                      struct sample *samples)
{
    struct start_gate gate = {
        .lock = PTHREAD_MUTEX_INITIALIZER,
        .changed = PTHREAD_COND_INITIALIZER,
        .remaining = opt->count
    };
    int created = 0;
    bool failed = false;

    for (; created < opt->count; created++) {
        struct worker *w = &workers[created];
        w->id = created;
        w->cpu = cpu;
        w->options = opt;
        w->gate = &gate;
        w->samples = samples ? samples + (size_t)created * ROUNDS : NULL;
        int error = start(w);
        if (error) {
            arrive(&gate, NULL);
            fprintf(stderr, "Cannot start thread %d: %s\n", created, strerror(error));
            if (error == EPERM && opt->workers[created].type == SCHED_FIFO)
                fputs("FIFO scheduling denied. Try the NORMAL example.\n", stderr);
            failed = true;
            break;
        }
    }
    for (int i = 0; i < created; i++) {
        check(pthread_join(workers[i].thread, NULL), "join thread");
        if (workers[i].error) {
            fprintf(stderr, "Thread %d failed: %s\n", i, strerror(workers[i].error));
            failed = true;
        }
    }
    check(pthread_cond_destroy(&gate.changed), "destroy condition");
    check(pthread_mutex_destroy(&gate.lock), "destroy mutex");

    if (failed)
        return -1;
    return samples ? write_trace(opt->trace, samples, opt->count) : 0;
}

int main(int argc, char **argv)
{
    struct options opt;
    if (parse_options(argc, argv, &opt))
        return EXIT_FAILURE;

    int status = EXIT_FAILURE;
    int cpu = pin_to_one_cpu();
    if (cpu < 0) {
        perror("CPU affinity");
        free(opt.workers);
        return status;
    }

    struct worker *workers = calloc((size_t)opt.count, sizeof(*workers));
    struct sample *samples = opt.trace ? calloc((size_t)opt.count, ROUNDS * sizeof(*samples)) : NULL;
    if (!workers || (opt.trace && !samples))
        perror("experiment allocation");
    else if (experiment(&opt, cpu, workers, samples) == 0)
        status = EXIT_SUCCESS;

    free(samples);
    free(workers);
    free(opt.workers);
    return status;
}
