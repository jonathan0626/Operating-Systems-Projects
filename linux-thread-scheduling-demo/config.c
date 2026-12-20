#define _GNU_SOURCE
#include "demo.h"

#include <errno.h>
#include <getopt.h>
#include <limits.h>
#include <math.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void usage(const char *program, FILE *stream)
{
    fprintf(stream,
            "Usage: %s -n THREADS -t SECONDS -s POLICIES -p PRIORITIES [--trace FILE]\n"
            "  Use NORMAL with -1 or FIFO with a real-time priority.\n"
            "  Supply one comma-separated value per worker in each list.\n"
            "  --trace - writes CSV to standard output.\n", program);
}

static int parse_int(const char *text, int *out)
{
    char *end;
    if (!text || !*text || text[strspn(text, "+-0123456789")])
        return -1;

    errno = 0;
    long value = strtol(text, &end, 10);
    if (errno || *end || value < INT_MIN || value > INT_MAX)
        return -1;
    *out = (int)value;
    return 0;
}

static int parse_wait(const char *text, uint64_t *out)
{
    char *end;
    if (!*text || text[strspn(text, "+-.0123456789eE")])
        return -1;

    errno = 0;
    double seconds = strtod(text, &end);
    if (errno || *end || !isfinite(seconds) ||
        seconds < 1e-9 || seconds >= INT64_MAX / 1e9)
        return -1;
    *out = (uint64_t)(seconds * 1e9 + 0.5);
    return 0;
}

static int parse_workers(struct options *opt, char *policies, char *priorities)
{
    int low = sched_get_priority_min(SCHED_FIFO);
    int high = sched_get_priority_max(SCHED_FIFO);
    if (low < 0 || high < 0) {
        perror("FIFO priority range");
        return -1;
    }

    /* Reject impossible counts before allocating storage for them. */
    if (strlen(policies) < (size_t)opt->count || strlen(priorities) < (size_t)opt->count)
        return -1;

    opt->workers = calloc((size_t)opt->count, sizeof(*opt->workers));
    if (!opt->workers) {
        perror("worker configuration");
        return -1;
    }

    for (int i = 0; i < opt->count; i++) {
        /* strsep preserves empty fields, including a trailing comma. */
        const char *name = strsep(&policies, ",");
        int priority;
        if (!name || parse_int(strsep(&priorities, ","), &priority))
            return -1;
        if (strcmp(name, "NORMAL") == 0 && priority == -1)
            opt->workers[i] = (struct policy){ SCHED_OTHER, 0 };
        else if (strcmp(name, "FIFO") == 0 && priority >= low && priority <= high)
            opt->workers[i] = (struct policy){ SCHED_FIFO, priority };
        else
            return -1;
    }
    return (policies || priorities) ? -1 : 0;
}

int parse_options(int argc, char **argv, struct options *opt)
{
    static const struct option flags[] = {
        { "trace", required_argument, NULL, 'T' },
        { "help", no_argument, NULL, 'h' },
        { NULL, 0, NULL, 0 }
    };
    char *policies = NULL, *priorities = NULL;
    int flag;

    *opt = (struct options){0};
    while ((flag = getopt_long(argc, argv, "n:t:s:p:h", flags, NULL)) != -1) {
        switch (flag) {
        case 'n':
            if (opt->count || parse_int(optarg, &opt->count) || opt->count < 1)
                goto invalid;
            break;
        case 't':
            if (opt->wait_ns || parse_wait(optarg, &opt->wait_ns))
                goto invalid;
            break;
        case 's':
            if (policies)
                goto invalid;
            policies = optarg;
            break;
        case 'p':
            if (priorities)
                goto invalid;
            priorities = optarg;
            break;
        case 'T':
            if (opt->trace || !*optarg)
                goto invalid;
            opt->trace = optarg;
            break;
        case 'h':
            usage(argv[0], stdout);
            exit(EXIT_SUCCESS);
        default:
            goto invalid;
        }
    }

    if (optind != argc || !opt->count || !opt->wait_ns || !policies || !priorities ||
        parse_workers(opt, policies, priorities))
        goto invalid;
    return 0;

invalid:
    free(opt->workers);
    opt->workers = NULL;
    usage(argv[0], stderr);
    return -1;
}
