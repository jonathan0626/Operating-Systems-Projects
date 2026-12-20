#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "kfetch.h"

static void usage(FILE *stream)
{
	fprintf(stream, "Usage: kfetch_cli [MASK]\n"
		"Read " KFETCH_DEVICE " or set its mask first (0..63, decimal or 0x hex).\n"
		"1 release, 2 CPU count, 4 architecture, 8 memory, 16 uptime, 32 processes.\n");
}

static int parse_mask(const char *arg, __u32 *mask)
{
	char *end;
	unsigned long value;
	int hex = arg[0] == '0' && (arg[1] == 'x' || arg[1] == 'X');

	if (arg[0] < '0' || arg[0] > '9')
		return -1;
	errno = 0;
	value = strtoul(arg, &end, hex ? 16 : 10);
	if (errno || *end || value > KFETCH_FULL_INFO)
		return -1;
	*mask = (__u32)value;
	return 0;
}

static int show_report(int fd)
{
	char buffer[256];
	ssize_t n;

	for (;;) {
		n = read(fd, buffer, sizeof(buffer));
		if (n < 0) {
			if (errno == EINTR)
				continue;
			perror("read " KFETCH_DEVICE);
			return 1;
		}
		if (n == 0)
			break;
		if (fwrite(buffer, 1, (size_t)n, stdout) != (size_t)n) {
			perror("stdout");
			return 1;
		}
	}
	if (fflush(stdout)) {
		perror("stdout");
		return 1;
	}
	return 0;
}

int main(int argc, char **argv)
{
	__u32 mask = 0;
	int fd, status;

	if (argc == 2 && !strcmp(argv[1], "--help")) {
		usage(stdout);
		return 0;
	}
	if (argc > 2 || (argc == 2 && parse_mask(argv[1], &mask))) {
		usage(stderr);
		return 2;
	}
	fd = open(KFETCH_DEVICE, argc == 2 ? O_RDWR : O_RDONLY);
	if (fd < 0) {
		perror("open " KFETCH_DEVICE);
		return 1;
	}
	if (argc == 2) {
		ssize_t n = write(fd, &mask, sizeof(mask));

		if (n != sizeof(mask)) {
			if (n >= 0)
				errno = EIO;
			perror("write " KFETCH_DEVICE);
			close(fd);
			return 1;
		}
	}
	status = show_report(fd);
	if (close(fd)) {
		perror("close " KFETCH_DEVICE);
		return 1;
	}
	return status;
}
