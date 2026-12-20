#ifndef KFETCH_REPORT_H
#define KFETCH_REPORT_H

#ifdef __KERNEL__
#include <linux/errno.h>
#include <linux/kernel.h>
#include <linux/string.h>
#else
#include <errno.h>
#include <stdio.h>
#include <string.h>
#endif
#include "kfetch.h"

#define KFETCH_NAME_SIZE   65
#define KFETCH_FIELD_SIZE  80
/* Eight rows of 19 logo columns, a space, a field and one newline. */
#define KFETCH_OUTPUT_SIZE ((KFETCH_NUM_INFO + 2) * (20 + KFETCH_FIELD_SIZE) + 1)

struct kfetch_data {
	char hostname[KFETCH_NAME_SIZE];
	char release[KFETCH_NAME_SIZE];
	char machine[KFETCH_NAME_SIZE];
	unsigned int online, possible, processes;
	unsigned long long free_mb, total_mb, uptime_minutes;
};

/* The same renderer runs in the module and the unprivileged fixture test. */
static int kfetch_format(char *out, size_t capacity, const struct kfetch_data *s,
			 __u32 mask)
{
	static const char logo[][20] = {
		"        .-.        ",
		"       (.. |       ",
		"       <>  |       ",
		"      / --- \\      ",
		"     ( |   | )     ",
		"    |\\_)__(_//|    ",
		"  <__)------(__>   ",
	};
	const size_t logo_rows = sizeof(logo) / sizeof(logo[0]);
	/* Each UTS field is at most 64 bytes. The longest label is 8 bytes. */
	char lines[KFETCH_NUM_INFO + 2][KFETCH_FIELD_SIZE];
	size_t i, n = 2, used = 0;
	int len;

	if (!kfetch_valid_mask(mask))
		return -EINVAL;

	len = snprintf(lines[0], sizeof(lines[0]), "%s", s->hostname);
	if (len < 0 || (size_t)len >= sizeof(lines[0]))
		return -ENOSPC;
	memset(lines[1], '-', (size_t)len);
	lines[1][len] = '\0';
	if (mask & KFETCH_RELEASE)
		snprintf(lines[n++], sizeof(lines[0]), "Kernel: %s", s->release);
	if (mask & KFETCH_CPU_MODEL)
		snprintf(lines[n++], sizeof(lines[0]), "CPU: %s", s->machine);
	if (mask & KFETCH_NUM_CPUS)
		snprintf(lines[n++], sizeof(lines[0]), "CPUs: %u / %u",
			 s->online, s->possible);
	if (mask & KFETCH_MEM)
		snprintf(lines[n++], sizeof(lines[0]), "Mem: %llu / %llu MB",
			 s->free_mb, s->total_mb);
	if (mask & KFETCH_NUM_PROCS)
		snprintf(lines[n++], sizeof(lines[0]), "Procs: %u", s->processes);
	if (mask & KFETCH_UPTIME)
		snprintf(lines[n++], sizeof(lines[0]), "Uptime: %llu mins",
			 s->uptime_minutes);

	for (i = 0; i < n || i < logo_rows; ++i) {
		const char *left = i < logo_rows ? logo[i] : "";

		if (i < n && lines[i][0])
			len = snprintf(out + used, capacity - used,
				       "%-19s %s\n", left, lines[i]);
		else
			len = snprintf(out + used, capacity - used, "%s\n", left);
		if (len < 0 || (size_t)len >= capacity - used)
			return -ENOSPC;
		used += (size_t)len;
	}
	return (int)used;
}

#endif
