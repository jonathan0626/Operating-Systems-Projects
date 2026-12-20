/* Link-time fault injection. Only the main thread calls pthread_create. */
#include <errno.h>
#include <pthread.h>

int __real_pthread_create(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);

int __wrap_pthread_create(pthread_t *id, const pthread_attr_t *attr,
                          void *(*entry)(void *), void *arg)
{
    static int calls;
    if (++calls == 2)
        return EPERM;
    return __real_pthread_create(id, attr, entry, arg);
}
