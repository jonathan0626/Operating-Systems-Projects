CC     = riscv64-linux-gnu-gcc
CFLAGS = -Wall -Wextra -O2 -pthread

TARGET = sched_demo
SRCS   = $(TARGET).c

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(SRCS)
	$(CC) $(CFLAGS) -static -o $@ $^

clean:
	rm -f $(TARGET)
