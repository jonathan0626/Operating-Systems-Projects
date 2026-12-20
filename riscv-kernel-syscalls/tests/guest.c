#define _GNU_SOURCE
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <unistd.h>

/* Private to the patched Linux 6.1 image. Never dispatch these on the host. */
#define LAB_REVSTR 451
#define LAB_TEMPBUF 452
#define MAX_REVERSE (1024 * 1024)
#define MAX_ENTRIES 64
#define ENTRY_SIZE 4096

enum mode { PRINT, ADD, REMOVE };

#define CHECK(expr) do {                                                   \
	errno = 0;                                                         \
	if (!(expr)) {                                                     \
		fprintf(stderr, "FAIL %s:%d: %s (errno %d)\n",             \
			__func__, __LINE__, #expr, errno);                 \
		exit(EXIT_FAILURE);                                        \
	}                                                                  \
} while (0)
#define EXPECT_ERR(call, code) CHECK((call) == -1 && errno == (code))

static long revstr(void *buf, size_t len)
{
	return syscall(LAB_REVSTR, buf, len);
}

static long tempbuf(enum mode mode, void *data, size_t size)
{
	return syscall(LAB_TEMPBUF, mode, data, size);
}

static void test_reverse(void)
{
	static char limit[MAX_REVERSE];
	unsigned char input[] = { 'a', 0, 'b', 0xff, 'd', '!' };
	unsigned char expected[] = { 'd', 0xff, 'b', 0, 'a', '!' };

	CHECK(revstr(input, 5) == 0);
	CHECK(memcmp(input, expected, sizeof(input)) == 0);
	CHECK(revstr(input, 1) == 0 && input[0] == 'd');

	limit[0] = 'x';
	limit[MAX_REVERSE - 1] = 'y';
	CHECK(revstr(limit, MAX_REVERSE) == 0);
	CHECK(limit[0] == 'y' && limit[MAX_REVERSE - 1] == 'x');
	EXPECT_ERR(revstr(NULL, 1), EINVAL);
	EXPECT_ERR(revstr(input, 0), EINVAL);
	EXPECT_ERR(revstr(limit, MAX_REVERSE + 1), EINVAL);
	EXPECT_ERR(revstr((void *)UINTPTR_MAX, 1), EFAULT);
	puts("PASS revstr bytes and limits");
}

static void expect_print(size_t capacity, const char *expected, size_t len)
{
	char out[32];

	CHECK(len < capacity && capacity < sizeof(out));
	memset(out, '#', sizeof(out));
	CHECK(tempbuf(PRINT, out, capacity) == (long)len);
	CHECK(memcmp(out, expected, len) == 0);
	CHECK(out[len] == '\0' && out[len + 1] == '#');
}

static void test_list(void)
{
	char key[] = { 'a', '\0', 'b' };

	expect_print(8, "", 0);
	EXPECT_ERR(tempbuf(99, key, 1), EINVAL);
	EXPECT_ERR(tempbuf(ADD, NULL, 1), EFAULT);
	EXPECT_ERR(tempbuf(PRINT, key, 0), EFAULT);
	EXPECT_ERR(tempbuf(ADD, (void *)UINTPTR_MAX, 1), EFAULT);
	EXPECT_ERR(tempbuf(REMOVE, (void *)UINTPTR_MAX, 1), EFAULT);
	EXPECT_ERR(tempbuf(PRINT, (void *)UINTPTR_MAX, 1), EFAULT);
	EXPECT_ERR(tempbuf(ADD, key, ENTRY_SIZE + 1), E2BIG);
	EXPECT_ERR(tempbuf(REMOVE, key, SIZE_MAX), E2BIG);

	CHECK(tempbuf(ADD, key, sizeof(key)) == 0);
	CHECK(tempbuf(ADD, "xyz", 3) == 0);
	CHECK(tempbuf(ADD, key, sizeof(key)) == 0);
	EXPECT_ERR(tempbuf(REMOVE, key, 1), ENOENT);
	EXPECT_ERR(tempbuf(REMOVE, "a\0c", 3), ENOENT);
	expect_print(1, "", 0);
	expect_print(5, "a\0b ", 4);
	expect_print(6, "a\0b x", 5);
	expect_print(12, "a\0b xyz a\0b", 11);

	CHECK(tempbuf(REMOVE, key, sizeof(key)) == 0);
	expect_print(16, "xyz a\0b", 7);
	CHECK(tempbuf(REMOVE, key, sizeof(key)) == 0);
	EXPECT_ERR(tempbuf(REMOVE, key, sizeof(key)), ENOENT);
	CHECK(tempbuf(REMOVE, "xyz", 3) == 0);
	expect_print(8, "", 0);
	puts("PASS tempbuf faults, duplicates and truncation");
}

static void test_capacity(void)
{
	static char entry[ENTRY_SIZE];
	static char out[MAX_ENTRIES * (ENTRY_SIZE + 1) + 1];
	size_t len = sizeof(out) - 2;

	memset(entry, 'z', sizeof(entry));
	for (int i = 0; i < MAX_ENTRIES; i++)
		CHECK(tempbuf(ADD, entry, sizeof(entry)) == 0);
	EXPECT_ERR(tempbuf(ADD, "x", 1), ENOSPC);

	out[len + 1] = '#';
	CHECK(tempbuf(PRINT, out, sizeof(out)) == (long)len);
	for (int i = 0; i < MAX_ENTRIES; i++) {
		char *chunk = out + i * (ENTRY_SIZE + 1);

		CHECK(memcmp(chunk, entry, ENTRY_SIZE) == 0);
		CHECK(chunk[ENTRY_SIZE] == (i == MAX_ENTRIES - 1 ? '\0' : ' '));
		CHECK(tempbuf(REMOVE, entry, sizeof(entry)) == 0);
	}
	CHECK(out[len + 1] == '#');
	expect_print(8, "", 0);
	puts("PASS tempbuf full list and recovery");
}

static void test_concurrent_access(void)
{
	enum { WORKERS = 4, ROUNDS = 16 };
	pid_t children[WORKERS];
	int gate[2];

	CHECK(tempbuf(ADD, "x", 1) == 0);
	CHECK(pipe(gate) == 0);
	for (int i = 0; i < WORKERS; i++) {
		children[i] = fork();
		CHECK(children[i] >= 0);
		if (children[i] == 0) {
			char key = 'A' + i;
			char unused;

			close(gate[1]);
			CHECK(read(gate[0], &unused, 1) == 0);
			close(gate[0]);
			for (int j = 0; j < ROUNDS; j++) {
				CHECK(tempbuf(ADD, &key, 1) == 0);
				expect_print(2, "x", 1);
				CHECK(tempbuf(REMOVE, &key, 1) == 0);
			}
			_exit(EXIT_SUCCESS);
		}
	}
	close(gate[0]);
	close(gate[1]); /* Release all readers once every worker has forked. */
	for (int i = 0; i < WORKERS; i++) {
		int status;

		CHECK(waitpid(children[i], &status, 0) == children[i]);
		CHECK(WIFEXITED(status) && WEXITSTATUS(status) == EXIT_SUCCESS);
	}
	expect_print(16, "x", 1);
	CHECK(tempbuf(REMOVE, "x", 1) == 0);
	puts("PASS tempbuf concurrent processes");
}

static bool matches_guest(const char *machine, const char *release)
{
	return !strcmp(machine, "riscv64") && !strcmp(release, "6.1.0-oslab");
}

int main(void)
{
	struct utsname kernel;

#ifdef TEST_GUARD_ONLY
	CHECK(matches_guest("riscv64", "6.1.0-oslab"));
	CHECK(!matches_guest("x86_64", "6.1.0-oslab"));
	CHECK(!matches_guest("riscv64", "6.1.0"));
	CHECK(!matches_guest("riscv64", "6.1.0-oslab-extra"));
	puts("PASS syscall guest guard");
	return EXIT_SUCCESS;
#endif
#if !defined(__riscv) || __riscv_xlen != 64
	fputs("SKIP syscall suite requires a riscv64 binary\n", stderr);
	return 77;
#endif
	CHECK(uname(&kernel) == 0);
	if (!matches_guest(kernel.machine, kernel.release)) {
		fputs("SKIP syscall suite requires riscv64 Linux 6.1.0-oslab\n", stderr);
		return 77;
	}

	setvbuf(stdout, NULL, _IONBF, 0);
	test_reverse();
	test_list();
	test_capacity();
	test_concurrent_access();
	puts("PASS syscall suite");
	return EXIT_SUCCESS;
}
