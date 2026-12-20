#include <fcntl.h>
#include <stdlib.h>
#include <unistd.h>

#include "kfetch_report.h"

/* CHECK remains active for optimized builds compiled with -DNDEBUG. */
#define CHECK(expr) do { \
	if (!(expr)) { \
		fprintf(stderr, "kfetch test line %d: %s\n", __LINE__, #expr); \
		exit(1); \
	} \
} while (0)

static void check_report(const char *text, __u32 mask)
{
	static const struct {
		__u32 flag;
		const char *label;
	} fields[] = {
		{ KFETCH_RELEASE, "Kernel: " },
		{ KFETCH_CPU_MODEL, "CPU: " },
		{ KFETCH_NUM_CPUS, "CPUs: " },
		{ KFETCH_MEM, "Mem: " },
		{ KFETCH_NUM_PROCS, "Procs: " },
		{ KFETCH_UPTIME, "Uptime: " },
	};
	const char *p = text;
	size_t i, rows = 2;

	CHECK(!strncmp(p, "        .-.        ", 19));
	for (i = 0; i < 2; i++) {
		const char *end = strchr(p, '\n');

		CHECK(end && end - p >= 19);
		p = end + 1;
	}
	for (i = 0; i < KFETCH_NUM_INFO; i++) {
		const char *end;
		size_t size = strlen(fields[i].label);

		if (!(mask & fields[i].flag))
			continue;
		end = strchr(p, '\n');
		CHECK(end && (size_t)(end - p) > 20 + size);
		CHECK(!memcmp(p + 20, fields[i].label, size));
		p = end + 1;
		rows++;
	}
	for (; rows < 7; rows++) {
		CHECK(strlen(p) >= 20 && p[19] == '\n');
		p += 20;
	}
	CHECK(*p == '\0');
}

static void offline_test(void)
{
	struct kfetch_data fixture = {
		.hostname = "lab",
		.release = "6.1",
		.machine = "riscv64",
		.online = 2, .possible = 4,
		.free_mb = 125, .total_mb = 512,
		.processes = 15, .uptime_minutes = 8,
	};
	char out[KFETCH_OUTPUT_SIZE];
	__u32 mask;
	int len;

	for (mask = 0; mask <= KFETCH_FULL_INFO; mask++) {
		len = kfetch_format(out, sizeof(out), &fixture, mask);
		CHECK(len > 0 && (size_t)len == strlen(out));
		check_report(out, mask);
		CHECK(kfetch_format(out, (size_t)len, &fixture, mask) == -ENOSPC);
	}
	CHECK(kfetch_format(out, sizeof(out), &fixture, 64) == -EINVAL);
	CHECK(kfetch_format(out, sizeof(out), &fixture, KFETCH_FULL_INFO) > 0);
	CHECK(strstr(out, "lab\n") && strstr(out, "---\n"));
	CHECK(strstr(out, "Mem: 125 / 512 MB\n"));
	CHECK(strstr(out, "CPUs: 2 / 4\n"));
	CHECK(strstr(out, "Uptime: 8 mins\n"));

	memset(fixture.hostname, 'x', sizeof(fixture.hostname) - 1);
	memset(fixture.release, 'y', sizeof(fixture.release) - 1);
	memset(fixture.machine, 'z', sizeof(fixture.machine) - 1);
	CHECK(kfetch_format(out, sizeof(out), &fixture, KFETCH_FULL_INFO) > 0);
	check_report(out, KFETCH_FULL_INFO);
	puts("kfetch: offline renderer PASS (64 masks)");
}

static void set_mask(int fd, __u32 mask)
{
	CHECK(write(fd, &mask, sizeof(mask)) == sizeof(mask));
}

static void read_report(int fd, __u32 mask, size_t chunk)
{
	char out[KFETCH_OUTPUT_SIZE];
	ssize_t n;
	size_t used = 0;

	do {
		CHECK(used + chunk < sizeof(out));
		n = read(fd, out + used, chunk);
		CHECK(n >= 0 && (size_t)n <= chunk);
		used += (size_t)n;
	} while (n);
	out[used] = '\0';
	CHECK(read(fd, out, 1) == 0);
	check_report(out, mask);
}

static void guest_test(void)
{
	const __u32 invalid[] = { 64, ~0U };
	int writer = open(KFETCH_DEVICE, O_WRONLY);
	int first, shared, next;
	__u32 mask;
	char c;

	CHECK(writer >= 0);
	for (mask = 0; mask <= KFETCH_FULL_INFO; mask++) {
		int fd = open(KFETCH_DEVICE, O_RDWR);

		CHECK(fd >= 0);
		set_mask(fd, mask);
		read_report(fd, mask, mask % 7 + 1);
		CHECK(close(fd) == 0);
	}

	set_mask(writer, KFETCH_RELEASE);
	CHECK(write(writer, invalid, 1) == -1 && errno == EINVAL);
	CHECK(write(writer, invalid, sizeof(invalid)) == -1 && errno == EINVAL);
	CHECK(write(writer, invalid, 4) == -1 && errno == EINVAL);
	CHECK(write(writer, invalid + 1, 4) == -1 && errno == EINVAL);

	/* The first reader is mid-report when the global mask changes. */
	first = open(KFETCH_DEVICE, O_RDONLY);
	next = open(KFETCH_DEVICE, O_RDONLY);
	CHECK(first >= 0 && next >= 0);
	shared = dup(first);
	CHECK(shared >= 0);
	CHECK(read(next, &c, 0) == 0);
	CHECK(read(first, &c, 1) == 1 && c == ' ');
	set_mask(writer, KFETCH_UPTIME);
	read_report(next, KFETCH_UPTIME, 13);

	/* dup() continues the original snapshot and shares the read offset. */
	{
		char out[KFETCH_OUTPUT_SIZE];
		ssize_t n;

		out[0] = c;
		n = read(shared, out + 1, sizeof(out) - 2);
		CHECK(n > 0);
		out[n + 1] = '\0';
		CHECK(read(first, &c, 1) == 0);
		check_report(out, KFETCH_RELEASE);
	}
	CHECK(close(shared) == 0);
	CHECK(close(first) == 0);
	CHECK(close(next) == 0);
	set_mask(writer, KFETCH_FULL_INFO);
	CHECK(close(writer) == 0);
	puts("kfetch: PASS");
}

int main(int argc, char **argv)
{
	if (argc == 2 && !strcmp(argv[1], "--offline"))
		offline_test();
	else if (argc == 1)
		guest_test();
	else
		return 2;
	return 0;
}
