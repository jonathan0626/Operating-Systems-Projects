#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <sched.h>
#include <time.h>
#include <errno.h>

#ifndef SCHED_NORMAL
#define SCHED_NORMAL SCHED_OTHER
#endif

typedef struct {
    int policy;
    int priority;
} thread_cfg_t;

typedef struct {
    int id;
    double wait_sec;
    thread_cfg_t cfg;
    pthread_barrier_t *barrier;
} thread_arg_t;

/* 忙等 time_wait 秒（不能用 sleep） */
static void busy_wait(double seconds) {
    struct timespec start, now;
    clock_gettime(CLOCK_MONOTONIC, &start);
    long long target_ns = (long long)(seconds * 1000000000LL);

    while (1) {
        clock_gettime(CLOCK_MONOTONIC, &now);
        long long elapsed_ns =
            (now.tv_sec - start.tv_sec) * 1000000000LL +
            (now.tv_nsec - start.tv_nsec);
        if (elapsed_ns >= target_ns) break;
    }
}

/* 解析 -s 的 NORMAL/FIFO 列表 */
static int parse_policies(const char *str, thread_cfg_t *cfgs, int n) {
    char *tmp = strdup(str);
    if (!tmp) return -1;

    int i = 0;
    char *saveptr = NULL;
    char *token = strtok_r(tmp, ",", &saveptr);
    while (token && i < n) {
        if (strcmp(token, "NORMAL") == 0) {
            cfgs[i].policy = SCHED_NORMAL;
            cfgs[i].priority = 0; /* 之後會由 priority-list 檢查 -1 */
        } else if (strcmp(token, "FIFO") == 0) {
            cfgs[i].policy = SCHED_FIFO;
        } else {
            free(tmp);
            return -1;
        }
        ++i;
        token = strtok_r(NULL, ",", &saveptr);
    }

    int ok = (i == n && token == NULL);
    free(tmp);
    return ok ? 0 : -1;
}

/* 解析 -p 的 priority 列表，並檢查合法性 */
static int parse_priorities(const char *str, thread_cfg_t *cfgs, int n) {
    char *tmp = strdup(str);
    if (!tmp) return -1;

    int min_prio = sched_get_priority_min(SCHED_FIFO);
    int max_prio = sched_get_priority_max(SCHED_FIFO);

    int i = 0;
    char *saveptr = NULL;
    char *token = strtok_r(tmp, ",", &saveptr);
    while (token && i < n) {
        char *endp = NULL;
        long val = strtol(token, &endp, 10);
        if (*token == '\0' || *endp != '\0') {
            free(tmp);
            return -1;
        }

        if (cfgs[i].policy == SCHED_NORMAL) {
            /* NORMAL 一定要是 -1 */
            if (val != -1) {
                free(tmp);
                return -1;
            }
            cfgs[i].priority = 0;
        } else if (cfgs[i].policy == SCHED_FIFO) {
            if (val < min_prio || val > max_prio) {
                free(tmp);
                return -1;
            }
            cfgs[i].priority = (int)val;
        } else {
            free(tmp);
            return -1;
        }

        ++i;
        token = strtok_r(NULL, ",", &saveptr);
    }

    int ok = (i == n && token == NULL);
    free(tmp);
    return ok ? 0 : -1;
}

static void usage(const char *prog) {
    fprintf(stderr,
            "Usage: %s -n <num_threads> -t <time_wait> "
            "-s <policy_list> -p <priority_list>\n",
            prog);
}

/* 每個 worker thread 的行為 */
static void *worker_func(void *arg) {
    thread_arg_t *ta = (thread_arg_t *)arg;

    /* 保險：把自己綁在 CPU 0 上 */
    cpu_set_t mask;
    CPU_ZERO(&mask);
    CPU_SET(0, &mask);
    pthread_setaffinity_np(pthread_self(), sizeof(mask), &mask);

    /* 等到所有 threads 都 ready */
    pthread_barrier_wait(ta->barrier);

    for (int i = 0; i < 3; ++i) {
        printf("Thread %d is running\n", ta->id);
        fflush(stdout);
        busy_wait(ta->wait_sec);
    }

    return NULL;
}

int main(int argc, char *argv[]) {
    int num_threads = -1;
    double wait_sec = -1.0;
    char *policy_str = NULL;
    char *prio_str = NULL;

    /* 解析指令列參數 */
    int opt;
    while ((opt = getopt(argc, argv, "n:t:s:p:")) != -1) {
        switch (opt) {
        case 'n':
            num_threads = atoi(optarg);
            break;
        case 't':
            wait_sec = atof(optarg);
            break;
        case 's':
            policy_str = optarg;
            break;
        case 'p':
            prio_str = optarg;
            break;
        default:
            usage(argv[0]);
            return 1;
        }
    }

    if (num_threads <= 0 || wait_sec <= 0.0 ||
        !policy_str || !prio_str) {
        usage(argv[0]);
        return 1;
    }

    thread_cfg_t *cfgs = calloc(num_threads, sizeof(thread_cfg_t));
    if (!cfgs) {
        perror("calloc");
        return 1;
    }

    if (parse_policies(policy_str, cfgs, num_threads) != 0) {
        fprintf(stderr, "Invalid policy list.\n");
        free(cfgs);
        return 1;
    }
    if (parse_priorities(prio_str, cfgs, num_threads) != 0) {
        fprintf(stderr, "Invalid priority list.\n");
        free(cfgs);
        return 1;
    }

    /* 把行程綁在 CPU 0（讓排程更好觀察） */
    cpu_set_t mask;
    CPU_ZERO(&mask);
    CPU_SET(0, &mask);
    if (sched_setaffinity(0, sizeof(mask), &mask) != 0) {
        perror("sched_setaffinity");
        /* 失敗也沒關係，繼續跑就好 */
    }

    pthread_t *ths = calloc(num_threads, sizeof(pthread_t));
    thread_arg_t *args = calloc(num_threads, sizeof(thread_arg_t));
    if (!ths || !args) {
        perror("calloc");
        free(cfgs);
        free(ths);
        free(args);
        return 1;
    }

    pthread_barrier_t barrier;
    if (pthread_barrier_init(&barrier, NULL, num_threads) != 0) {
        perror("pthread_barrier_init");
        free(cfgs);
        free(ths);
        free(args);
        return 1;
    }

    /* 建立 threads，設定各自的 policy / priority */
    for (int i = 0; i < num_threads; ++i) {
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setinheritsched(&attr, PTHREAD_EXPLICIT_SCHED);
        pthread_attr_setschedpolicy(&attr, cfgs[i].policy);

        struct sched_param sp;
        memset(&sp, 0, sizeof(sp));
        if (cfgs[i].policy == SCHED_FIFO) {
            sp.sched_priority = cfgs[i].priority;
        }
        pthread_attr_setschedparam(&attr, &sp);

        args[i].id = i;
        args[i].wait_sec = wait_sec;
        args[i].cfg = cfgs[i];
        args[i].barrier = &barrier;

        int ret = pthread_create(&ths[i], &attr, worker_func, &args[i]);
        pthread_attr_destroy(&attr);
        if (ret != 0) {
            errno = ret;
            perror("pthread_create");
            num_threads = i; /* 只 join 已經成功的那幾個 */
            break;
        }
    }

    for (int i = 0; i < num_threads; ++i) {
        pthread_join(ths[i], NULL);
    }

    pthread_barrier_destroy(&barrier);
    free(cfgs);
    free(ths);
    free(args);

    return 0;
}
