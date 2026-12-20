#ifndef KFETCH_H
#define KFETCH_H

/* One native-endian, four-byte mask per write. The order is part of the ABI. */
#include <linux/types.h>

#define KFETCH_NAME       "kfetch"
#define KFETCH_DEVICE     "/dev/" KFETCH_NAME
#define KFETCH_RELEASE    (1U << 0)
#define KFETCH_NUM_CPUS   (1U << 1)
#define KFETCH_CPU_MODEL  (1U << 2)
#define KFETCH_MEM        (1U << 3)
#define KFETCH_UPTIME     (1U << 4)
#define KFETCH_NUM_PROCS  (1U << 5)
#define KFETCH_NUM_INFO   6
#define KFETCH_FULL_INFO  ((1U << KFETCH_NUM_INFO) - 1)

static inline int kfetch_valid_mask(__u32 mask)
{
	return !(mask & ~KFETCH_FULL_INFO);
}

#endif
