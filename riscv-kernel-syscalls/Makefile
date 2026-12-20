CROSS_COMPILE ?= riscv64-linux-gnu-
HOSTCC ?= cc
CFLAGS ?= -O2
WARNINGS := -std=c11 -Wall -Wextra -Werror

.PHONY: guest test clean
guest: syscall_test

syscall_test: tests/guest.c Makefile
	$(CROSS_COMPILE)gcc $(CPPFLAGS) $(CFLAGS) $(WARNINGS) -static $< $(LDFLAGS) -o $@

# Parse the complete patch series and test only the guest identity check.
test:
	@set -eu; \
	set -- patches/*.patch; test "$$#" -eq 4; \
	git apply --numstat "$$@" >/dev/null; \
	bin=$$(mktemp); trap 'rm -f "$$bin"' EXIT; \
	$(HOSTCC) $(CFLAGS) $(WARNINGS) -DTEST_GUARD_ONLY tests/guest.c -o "$$bin"; \
	"$$bin"

clean:
	$(RM) syscall_test
