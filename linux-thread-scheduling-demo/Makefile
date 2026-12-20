CC ?= cc
CROSS_COMPILE ?= riscv64-linux-gnu-
CFLAGS ?= -O2 -g
WARNINGS = -std=c11 -Wall -Wextra -Wpedantic
SOURCES = sched_demo.c config.c trace.c

.PHONY: all riscv test clean
all: sched_demo

sched_demo: $(SOURCES) demo.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARNINGS) -pthread $(SOURCES) $(LDFLAGS) $(LDLIBS) -o $@

riscv: sched_demo.riscv

sched_demo.riscv: $(SOURCES) demo.h
	$(CROSS_COMPILE)gcc $(CPPFLAGS) $(CFLAGS) $(WARNINGS) -static -pthread $(SOURCES) $(LDFLAGS) $(LDLIBS) -o $@

tests/fail_second: $(SOURCES) demo.h tests/fail_second.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARNINGS) -pthread $(SOURCES) tests/fail_second.c \
		-Wl,--wrap=pthread_create $(LDFLAGS) $(LDLIBS) -o $@

test: sched_demo tests/fail_second
	python3 tests/test_sched.py

clean:
	$(RM) sched_demo sched_demo.riscv tests/fail_second
